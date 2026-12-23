#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
subckt_match.py - find which HSPICE subckts are the same circuit as your example subckts.

Quick start
    python3 subckt_match.py --examples demo/examples --candidates demo/candidates --html report.html

Needs only Python 3.6 or newer. If numpy and scipy are installed they are used to go faster;
the answers are the same without them.

How it decides (graph methods only: no training data, and subckt / net / device names are not compared)
  1. Read the netlists and flatten the hierarchy down to transistors, R, C, diodes ...
  2. Remove what does not change the circuit: fingers, dummies, decaps, D/S swaps, stack order.
  3. Turn each subckt into a graph: devices and nets are the nodes, pins are the edges.
  4. Compare the graphs and give one of these verdicts:

       IDENTICAL    proven   same graph, pin by pin
       EQUIVALENT   proven   same graph once the order inside series stacks is ignored
       CONTAINS     proven   the whole example sits inside the candidate, which has extra devices
       PART OF      proven   the candidate is one piece of the example
       SIMILAR      scored   not the same: the best pin-by-pin alignment that could be found

     The score is the average of two shares: how much of the example's wiring is found in the candidate,
     and how much of the candidate's wiring the example explains. 100 = the same circuit.
"""
from __future__ import print_function

import argparse
import ast
import csv
import glob
import heapq
import json
import math
import os
import random
import re
import sys
import time
from collections import Counter, OrderedDict, defaultdict

try:
    import numpy as _np
    from scipy.optimize import linear_sum_assignment as _lsa
except ImportError:
    _np = _lsa = None

sys.setrecursionlimit(20000)


# =============================================================================================
# Settings
# =============================================================================================

class Config(object):
    """Everything you may want to adjust. Most of these have a command-line option."""

    def __init__(self):
        self.device_map = {}       # {'my_macro': 'n'}  kinds: n p r c l d npn pnp block
        self.power_names = []      # extra regular expressions for supply nets
        self.ground_names = []     # extra regular expressions for ground nets
        self.short_ohms = 1.0      # resistors at or below this value are treated as wires
        self.max_devices = 4000    # larger flattened subckts are reported, not compared
        self.keep_dummies = False  # True = compare dummies, decaps and antenna diodes too
        self.polarity = True       # also try the example with N and P swapped
        self.ignore_rc = False     # True = treat every R as a wire and drop every C and L
        self.accept = 85.0         # LIKELY needs this score ...
        self.margin = 5.0          # ... and this lead over the next best example ...
        self.evidence = 6.0        # ... and this many shared connections (tiny circuits prove little)
        self.min_score = 65.0      # below this: NO MATCH
        self.starts = 8            # alignment restarts per pair (more = slower, never worse)
        self.kicks = 30            # extra search rounds for the pairs that decide the ranking


RAIL_WEIGHT = 0.5       # a pin on a supply says less about a circuit than a pin on a signal net
POLARITY_FACTOR = 0.9   # score factor for a match that needs N and P swapped


# =============================================================================================
# 1. Reading HSPICE
# =============================================================================================

SCALE = {'t': 1e12, 'g': 1e9, 'meg': 1e6, 'x': 1e6, 'k': 1e3, 'm': 1e-3, 'mil': 25.4e-6,
         'u': 1e-6, 'n': 1e-9, 'p': 1e-12, 'f': 1e-15, 'a': 1e-18}
NUMBER = re.compile(r'^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(meg|mil|[tgxkmunpfa])?[a-z]*$')
NUMBER_IN_EXPR = re.compile(r'(?<![a-z0-9_.])((?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)'
                            r'(meg|mil|[tgxkmunpfa])?(?![a-z0-9_.(])')
FUNCTIONS = {'min': min, 'max': max, 'abs': abs, 'sqrt': math.sqrt, 'int': int, 'exp': math.exp,
             'log': math.log, 'log10': math.log10, 'pow': pow, 'floor': math.floor,
             'ceil': math.ceil, 'nint': round}


def is_number(text):
    return NUMBER.match(text) is not None


def number(text, env=None, depth=0):
    """Value of a SPICE number ('0.5u') or expression ("'wn*2'"). None if it cannot be resolved."""
    if text is None or isinstance(text, (int, float)):
        return text
    text = text.strip().strip('\'"').strip()
    m = NUMBER.match(text)
    if m:
        return float(m.group(1)) * SCALE.get(m.group(2), 1.0)
    if depth > 20:
        return None
    expr = NUMBER_IN_EXPR.sub(
        lambda k: repr(float(k.group(1)) * SCALE.get(k.group(2), 1.0)), text).replace('^', '**')
    try:
        return _evaluate(ast.parse(expr, mode='eval').body, env or {}, depth)
    except Exception:
        return None


def _evaluate(node, env, depth):
    kind = type(node).__name__
    if kind in ('Constant', 'Num'):
        return float(node.value if hasattr(node, 'value') else node.n)
    if kind == 'Name':
        value = number(env[node.id], env, depth + 1)
        if value is None:
            raise ValueError(node.id)
        return value
    if kind == 'UnaryOp':
        value = _evaluate(node.operand, env, depth)
        return -value if type(node.op).__name__ == 'USub' else value
    if kind == 'BinOp':
        a, b = _evaluate(node.left, env, depth), _evaluate(node.right, env, depth)
        return {'Add': lambda: a + b, 'Sub': lambda: a - b, 'Mult': lambda: a * b,
                'Div': lambda: a / b, 'Pow': lambda: a ** b}[type(node.op).__name__]()
    if kind == 'Call':
        return float(FUNCTIONS[node.func.id](*[_evaluate(x, env, depth) for x in node.args]))
    raise ValueError(kind)


CDL_MODEL = re.compile(r'\$\[\s*([^\]\s]+)\s*\]')
CDL_PARAM = re.compile(r'\$\.?([A-Za-z_]\w*)\s*=')


def strip_comment(line):
    """Cut a '$ comment'. CDL-style '$[model]' and '$W=1u' are kept because they carry data."""
    quote, i = None, 0
    while i < len(line):
        c = line[i]
        if quote:
            quote = None if c == quote else quote
        elif c in '\'"':
            quote = c
        elif c == '$' and (i == 0 or line[i - 1] in ' \t,'):
            m = CDL_MODEL.match(line, i)
            if m:
                line = line[:i] + 'cdl_model=' + m.group(1) + ' ' + line[m.end():]
                continue
            m = CDL_PARAM.match(line, i)
            if m:
                line = line[:i] + m.group(1) + '=' + line[m.end():]
                continue
            return line[:i].rstrip()
        i += 1
    return line


def logical_lines(text):
    """Yield (line number, text) with comments removed and '+' continuation lines joined."""
    current, start, glue = None, 0, False
    for no, raw in enumerate(text.splitlines(), 1):
        s = raw.strip()
        if not s or s[0] == '*':
            continue
        s = strip_comment(s)
        if not s:
            continue
        if glue:
            current += s
        elif s[0] == '+':
            current = s[1:] if current is None else current + ' ' + s[1:]
        else:
            if current is not None:
                yield start, current
            current, start = s, no
        glue = current.endswith('\\')
        if glue:
            current = current.rstrip('\\')
    if current is not None:
        yield start, current


def tokenize(line):
    """Split on blanks and commas; 'quoted expressions' and name=value stay in one piece."""
    if not re.search(r"['\"(,]|\s=|=\s", line):
        return line.split()                           # the common case, much faster
    out, cur, quote, depth, after_eq = [], '', None, 0, False
    for c in line:
        if quote:
            cur += c
            if c == quote:
                quote = None
            continue
        if c in ' \t,' and depth == 0:
            if after_eq:
                continue
            if cur:
                out.append(cur)
                cur = ''
            continue
        if c == '=' and depth == 0:
            if not cur and out:
                cur = out.pop()
            cur += c
            after_eq = True
            continue
        after_eq = False
        if c in '\'"':
            quote = c
        elif c == '(':
            depth += 1
        elif c == ')':
            depth = max(0, depth - 1)
        cur += c
    if cur:
        out.append(cur)
    return out


class Card(object):
    """One element line, e.g.  M1 d g s b nch w=1u l=30n"""
    __slots__ = ('letter', 'name', 'words', 'params', 'line')


class Subckt(object):
    def __init__(self, label, path, line):
        self.label = label               # name as written
        self.name = label.lower()
        self.path, self.line = path, line
        self.ports, self.params, self.cards, self.shorts = [], {}, [], []
        self.scope = {}                  # subckts defined in the same file


def split_params(tokens):
    words, params = [], {}
    for t in tokens:
        t = t.lower()
        if t[0] not in '\'"' and '=' in t:
            key, value = t.split('=', 1)
            params[key] = value
        elif t not in ('/', 'params:'):
            words.append(t)
    return words, params


class Netlist(object):
    """All subckts read from a set of files."""

    def __init__(self, cfg):
        self.cfg = cfg
        self.subckts = []
        self.by_name = {}
        self.globals = set()
        self.models = {}
        self.params = {}
        self.warnings = OrderedDict()
        self.undefined = OrderedDict()                # called, but defined nowhere
        self._seen = set()

    def warn(self, text):
        self.warnings[text] = self.warnings.get(text, 0) + 1

    def read_file(self, path):
        real = os.path.realpath(path)
        if real not in self._seen:
            self._seen.add(real)
            self.read_text(self._text(path), path)

    @staticmethod
    def _text(path):
        with open(path, encoding='utf-8-sig', errors='replace') as f:
            return f.read()

    def read_text(self, text, path='<text>'):
        scope, stack, first = {}, [], len(self.subckts)
        top = Subckt(os.path.splitext(os.path.basename(path))[0], path, 1)

        def feed(text, path, trail):
            for no, line in logical_lines(text):
                tok = tokenize(line)
                if not tok:
                    continue
                head = tok[0].lower()
                here = stack[-1] if stack else top
                if head[0].isalpha():
                    card = Card()
                    card.letter, card.name, card.line = head[0], head, no
                    card.words, card.params = split_params(tok[1:])
                    here.cards.append(card)
                elif head in ('.subckt', '.macro') and len(tok) > 1:
                    sub = Subckt(tok[1], path, no)
                    sub.ports, sub.params = split_params(tok[2:])
                    sub.scope = scope
                    stack.append(sub)
                elif head in ('.ends', '.eom'):
                    if stack:
                        self._add(stack.pop(), scope)
                elif head in ('.param', '.params', '.parameter', '.parameters'):
                    (here.params if stack else self.params).update(split_params(tok[1:])[1])
                elif head == '.global':
                    self.globals.update(t.lower() for t in tok[1:])
                elif head == '.model' and len(tok) > 2:
                    self.models[tok[1].lower().split('.')[0]] = tok[2].lower().split('(')[0]
                elif head == '.connect' and len(tok) > 2:
                    here.shorts.append((tok[1].lower(), tok[2].lower()))
                elif head in ('.include', '.inc') and len(tok) > 1:      # inserted as text, as HSPICE does
                    name = os.path.expandvars(tok[1].strip('\'"'))
                    name = os.path.realpath(os.path.join(os.path.dirname(path), name))
                    if not os.path.isfile(name):
                        self.warn('include file not found: %s' % tok[1])
                    elif name not in trail and (stack or name not in self._seen):
                        self._seen.add(name)
                        feed(self._text(name), name, trail + (name,))
                elif head == '.lib' and len(tok) > 2:
                    self.warn('.lib %s was not opened: model libraries are not needed' % tok[1])
                elif head == '.if':
                    self.warn('%s uses .if blocks: every branch is read' % os.path.basename(path))

        feed(text, path, (os.path.realpath(path),))
        while stack:
            sub = stack.pop()
            self.warn('%s: .subckt %s has no .ends' % (os.path.basename(path), sub.label))
            self._add(sub, scope)
        if len(self.subckts) == first:                # flat netlist without any .subckt
            top.cards = [c for c in top.cards if c.line != 1]      # line 1 is the HSPICE title
            if any(c.letter in 'mxq' for c in top.cards):
                top.scope = scope
                self._add(top, scope)

    def _add(self, sub, scope):
        scope[sub.name] = sub
        if sub.name in self.by_name:
            self.warn('subckt %s is defined more than once' % sub.label)
        self.by_name.setdefault(sub.name, sub)
        self.subckts.append(sub)


# =============================================================================================
# 2. Which device is it?
# =============================================================================================

NMOS_NAME = re.compile(r'nmos|nfet|(?:^|_)nch|(?:^|_)n[a-z]{0,2}[lshru]vt|[lshru]vtn(?:_|\d|$)')
PMOS_NAME = re.compile(r'pmos|pfet|(?:^|_)pch|(?:^|_)p[a-z]{0,2}[lshru]vt|[lshru]vtp(?:_|\d|$)')
CAP_NAME = re.compile(r'cap(?!t)|mim|mom|varac')
RES_NAME = re.compile(r'^r|res|poly')
WIRE_NAME = re.compile(r'^rm\d|metres|res_generic_m|net_?tie|jumper')
GROUND_NODES = ('0', 'gnd', 'gnd!', 'ground')


def mos_by_name(model):
    n, p = NMOS_NAME.search(model), PMOS_NAME.search(model)
    if n and p:
        return 'N' if n.start() < p.start() else 'P'
    return 'N' if n else 'P' if p else None


KIND_WORDS = {'n': 'N', 'nmos': 'N', 'p': 'P', 'pmos': 'P', 'r': 'R', 'res': 'R', 'c': 'C', 'cap': 'C',
              'l': 'L', 'ind': 'L', 'd': 'D', 'diode': 'D', 'npn': 'QN', 'pnp': 'QP', 'block': 'X'}


def device_kind(card, lib, target=None):
    """Return (kind, nodes, model) for an element line, or None when it is a call of 'target'."""
    letter, w, cfg = card.letter, card.words, lib.cfg
    not_understood = ('?', w, '')

    def model_at(first, last):
        """Index of the model name. The bulk / substrate node before it is optional in SPICE."""
        top = min(last + 2, len(w) - 1)
        for i in range(top, first - 1, -1):
            if w[i] in cfg.device_map or w[i] in lib.models or mos_by_name(w[i]):
                return i
        for i in range(min(last, top), first - 1, -1):
            if not is_number(w[i]):
                return i
        return None

    if letter in 'mj':
        i = model_at(3, 4)
        if i is None:
            return not_understood
        model = w[i]
        kind = KIND_WORDS.get(cfg.device_map.get(model))
        if kind is None and model in lib.models:
            kind = {'n': 'N', 'p': 'P'}.get(lib.models[model][:1])
        kind = kind or mos_by_name(model)
        for letter_at_end in (model[0], model[-1]):   # n12_ckt, p33 ... lvn, hvp
            if kind is None and letter_at_end in 'np':
                kind = letter_at_end.upper()
        for key, value in zip(('l', 'w'), w[i + 1:]):
            card.params.setdefault(key, value)
        return (kind or 'M', w[:i], model)
    if letter == 'q':
        i = model_at(3, 4)
        if i is None:
            return not_understood
        text = lib.models.get(w[i], '') + ' ' + w[i]
        kind = KIND_WORDS.get(cfg.device_map.get(w[i])) or \
            ('QP' if 'pnp' in text else 'QN' if 'npn' in text else 'QP' if w[i][0] == 'p' else 'QN')
        return (kind, w[:i], w[i])
    if letter in 'drclviefgh' and len(w) < 2:
        return not_understood
    if letter == 'd':
        return ('D', w[:2], w[2] if len(w) > 2 else '')
    if letter in 'rcl':
        model = card.params.get('cdl_model', '')
        for t in w[2:]:
            if is_number(t) or t[0] in '\'"':
                card.params.setdefault('value', t)
            else:
                model = model or t
        return (letter.upper(), w[:2], model)
    if letter in 'viefgh':
        return (letter.upper(), w[:2], '')
    if letter != 'x' or not w:
        return not_understood

    # X line: either a subckt call or a PDK transistor / resistor / capacitor macro
    name, nodes, given = w[-1], w[:-1], card.params
    if name in cfg.device_map:
        kind = KIND_WORDS.get(cfg.device_map[name], 'X')
        return (kind if kind != 'X' else 'X:' + name, nodes, name)
    sized = 'l' in given and ('w' in given or 'nfin' in given)
    kind = None
    if ('npn' in name or 'pnp' in name) and 3 <= len(nodes) <= 4:
        kind = 'QN' if 'npn' in name else 'QP'
    elif 3 <= len(nodes) <= 6 and (sized or re.match(r'[np](?:ch|mos|fet)', name)) and mos_by_name(name):
        kind = mos_by_name(name)
    elif 4 <= len(nodes) <= 6 and sized and not (CAP_NAME.search(name) or 'res' in name):
        kind = name[0].upper() if name[0] in 'np' else 'M'      # M: decided later from its body tie
    elif 2 <= len(nodes) <= 3:
        if CAP_NAME.search(name) or (name[0] == 'c' and (sized or 'c' in given)):
            kind = 'C'
        elif RES_NAME.search(name) and ('l' in given or 'r' in given) or WIRE_NAME.search(name):
            kind = 'R'
        elif 'dio' in name or (name[0] == 'd' and 'area' in given):
            kind = 'D'
    if target is not None and not (kind and is_wrapper(target)):
        return None
    return (kind or 'X:' + name, nodes, name)


def is_wrapper(sub):
    """A PDK macro model: one transistor (or resistor) plus parasitics around it."""
    return sum(c.letter in 'mxq' for c in sub.cards) <= 1 and len(sub.cards) <= 12


# =============================================================================================
# 3. Flattening
# =============================================================================================

class Dev(object):
    """A flattened device. kind: N P R C L D QN QP V I ... or 'X:name' for an unknown block."""
    __slots__ = ('kind', 'name', 'pins', 'bulk', 'model', 'size')

    def __init__(self, kind, name, pins, bulk=None, model='', size=None):
        self.kind, self.name, self.pins = kind, name, tuple(pins)
        self.bulk, self.model, self.size = bulk, model, size


class TooBig(Exception):
    pass


def device_size(kind, params, env, mult):
    """One comparable number per device: W/L for MOS, ohms for R, farads for C."""
    def get(*names):
        for n in names:
            if n in params:
                v = number(params[n], env)
                if v is not None:
                    return v
        return None
    m = (get('m', 'mult', 'multi') or 1.0) * mult
    if kind in ('N', 'P', 'M'):
        length = get('l')
        width = get('w')
        if width is None:
            fins = get('nfin', 'nfins')
            if fins is not None:                      # one fin counts as roughly 0.1 um of width
                width = 1e-7 * fins * (get('nf', 'nfinger', 'fingers') or 1.0)
        return width / length * m if width and length else None
    if kind == 'R':
        value = get('value', 'r')
        if value is None:
            length, width = get('l'), get('w')
            value = length / width if length and width else None      # squares
        return value / m if value is not None and m else None
    if kind == 'C':
        value = get('value', 'c')
        if value is None:
            length, width = get('l', 'lr'), get('w', 'wr')
            value = length * width if length and width else None      # area
        return value * m if value is not None else None
    value = get('value', 'area')
    return value * m if value is not None else m


def flatten(sub, lib):
    """Expand every subckt call. Returns (devices, list of net pairs that are shorted together)."""
    cfg, devs, shorts, passives = lib.cfg, [], [], [0]

    def walk(sub, prefix, netmap, env, mult, trail):
        def net(name):
            if name in netmap:
                return netmap[name]
            if name in GROUND_NODES:
                return '0'
            if name in lib.globals or name.endswith('!'):
                return name
            if name in USUAL_SUPPLIES or user_supply(name, cfg):
                if prefix:
                    lib.warn('%s uses %s without a port: treated as a global supply' % (sub.label, name))
                return name
            return prefix + name

        for a, b in sub.shorts:
            shorts.append((net(a), net(b)))
        for card in sub.cards:
            target = None
            if card.letter == 'x' and card.words:     # same file first, then anywhere
                target = sub.scope.get(card.words[-1]) or lib.by_name.get(card.words[-1])
            found = device_kind(card, lib, target)
            if found is None:
                if target.name in trail:
                    lib.warn('%s calls itself: call ignored' % target.label)
                    continue
                nodes = card.words[:-1]
                if len(nodes) != len(target.ports):
                    lib.warn('%s: %s has %d nodes but %s has %d ports' % (
                        sub.label, card.name, len(nodes), target.label, len(target.ports)))
                child_map = dict(zip(target.ports, [net(n) for n in nodes]))
                child_env = dict(lib.params)
                child_env.update(target.params)
                for k, v in card.params.items():
                    value = number(v, env)
                    if value is not None:
                        child_env[k] = value
                m = number(card.params.get('m'), env) or 1.0
                walk(target, prefix + card.name + '.', child_map, child_env, mult * m,
                     trail + (target.name,))
                continue
            kind, nodes, model = found
            name = prefix + card.name
            if kind == '?':
                lib.warn('%s line %d: "%s" was not understood and is ignored' % (
                    os.path.basename(sub.path), card.line, card.name))
                continue
            pins = [net(n) for n in nodes]
            size = device_size(kind, card.params, env, mult)
            if kind in ('N', 'P', 'M'):
                devs.append(Dev(kind, name, pins[:3], pins[3] if len(pins) > 3 else None, model, size))
            elif kind == 'R':
                in_ohms = 'value' in card.params or 'r' in card.params
                if WIRE_NAME.search(model) or (in_ohms and size is not None and size <= cfg.short_ohms):
                    shorts.append((pins[0], pins[1]))
                else:
                    devs.append(Dev(kind, name, pins[:2], None, model, size))
            elif kind == 'V':
                volts = [t for t in card.words[2:] if t != 'dc'] + [card.params.get('dc', '')]
                if number(volts[0] or '1') == 0:
                    shorts.append((pins[0], pins[1]))
                else:
                    devs.append(Dev(kind, name, pins[:2], None, model, size))
            elif kind in ('QN', 'QP'):
                devs.append(Dev(kind, name, pins[:3], pins[3] if len(pins) > 3 else None, model, size))
            elif kind.startswith('X:'):
                if model not in cfg.device_map:
                    lib.undefined[model] = True
                devs.append(Dev(kind, name, pins, None, model, size))
            else:
                devs.append(Dev(kind, name, pins[:2], None, model, size))
            if kind not in ('R', 'C') and len(devs) - passives[0] > cfg.max_devices:
                raise TooBig()
            passives[0] += kind in ('R', 'C')

    env = dict(lib.params)
    env.update(sub.params)
    walk(sub, '', dict((p, p) for p in sub.ports), env, 1.0, (sub.name,))
    return devs, shorts


# =============================================================================================
# 4. Clean-up: supplies, shorts, dummies, fingers, stacks
# =============================================================================================

POWER_NAME = re.compile(r'^(?:[a-z]{1,4}_|[adpiq]|io)?(?:vdd|vcc|vpwr|vpp|vperi|vcore|vary)[a-z0-9_]*$')
GROUND_NAME = re.compile(r'^(?:[a-z]{1,4}_|[adpsq]|io)?(?:vss|gnd|vgnd|ground|vee|vsub|vbb|vkk)[a-z0-9_]*$')
NOT_RAIL = re.compile(r'(?:^|_)(?:en|enb|enable|sel|ok|good|pg|det|detect|ctl|ctrl|ref|sense|sns|fb|'
                      r'div|trim|virt|sw)\d*(?:$|_)|(?:en|enb|sel|ok|det|good|ref|sense|virt)\d*$|'
                      r'^v(?:dd|ss)v$')


USUAL_SUPPLIES = frozenset('vdd vss vcc vee gnd avdd avss dvdd dvss vddq vssq vpp vbb vpwr vgnd'.split())


def user_supply(net, cfg):
    """'pwr' or 'gnd' if the name matches a pattern given with --power or --ground."""
    for label, patterns in (('gnd', cfg.ground_names), ('pwr', cfg.power_names)):
        if any(re.search(p, net) for p in patterns):
            return label
    return None


def rail_by_name(net, cfg):
    """'pwr', 'gnd' or None, judged from the net name alone."""
    base = net.rstrip('!')
    if user_supply(base, cfg):
        return user_supply(base, cfg)
    if net == '0':
        return 'gnd'
    if NOT_RAIL.search(base):
        return None
    if GROUND_NAME.match(base):
        return 'gnd'
    return 'pwr' if POWER_NAME.match(base) else None


class Leaf(object):
    """One transistor (or R, C ...) after merging, with the original devices it stands for."""
    __slots__ = ('gate', 'names', 'size')

    def __init__(self, gate, names, size):
        self.gate, self.names, self.size = gate, names, size

    def joined(self, other, how):
        """how='add' (W/L in parallel, R in series, C in parallel) or 'reciprocal' (the opposite)"""
        a, b = self.size, other.size
        if a is None or b is None or (how == 'reciprocal' and not (a and b)):
            size = None
        else:
            size = a + b if how == 'add' else 1.0 / (1.0 / a + 1.0 / b)
        return Leaf(self.gate, self.names + other.names, size)

    def label(self):
        extra = len(self.names) - 1
        return self.names[0] + (' (+%d merged)' % extra if extra else '')


class Edge(object):
    """A two-terminal thing between nets a and b. 'body' depends on the reduction level."""
    __slots__ = ('kind', 'a', 'b', 'body')

    def __init__(self, kind, a, b, body):
        self.kind, self.a, self.b, self.body = kind, a, b, body

    def flipped(self):
        body = self.body.flipped() if isinstance(self.body, Chain) else self.body
        return Edge(self.kind, self.b, self.a, body)


class Chain(object):
    """Transistors in series, in order from a to b; mids are the hidden nets between them."""
    __slots__ = ('leaves', 'mids')

    def __init__(self, leaves, mids):
        self.leaves, self.mids = leaves, mids

    def flipped(self):
        return Chain(self.leaves[::-1], self.mids[::-1])

    def gates(self):
        return frozenset(x.gate for x in self.leaves)


class Expr(object):
    """Series/parallel tree of transistors. Children are unordered, so stack order is ignored."""
    __slots__ = ('op', 'key', 'kids', 'leaf')

    def __init__(self, op, key, kids, leaf):
        self.op, self.key, self.kids, self.leaf = op, key, kids, leaf


def expr_merge(a, b, how):
    if a.op == 'L':
        return Expr('L', a.key, (), a.leaf.joined(b.leaf, how))
    return Expr(a.op, a.key, tuple(expr_merge(x, y, how) for x, y in zip(a.kids, b.kids)), None)


def expr_join(op, a, b):
    how = 'reciprocal' if op == 'S' else 'add'
    kids = OrderedDict()
    for part in (a, b):
        for k in (part.kids if part.op == op else (part,)):
            kids[k.key] = expr_merge(kids[k.key], k, how) if k.key in kids else k
    ordered = sorted(kids.values(), key=lambda e: e.key)
    if len(ordered) == 1:
        return ordered[0]
    return Expr(op, (op,) + tuple(k.key for k in ordered), tuple(ordered), None)


def reduce_network(edges, fixed, level):
    """Merge parallel edges, and series edges that meet at a net nothing else touches.

    level 0: fingers and long-L units only  (used to prove IDENTICAL)
    level 1: also series stacks             (used for scoring)
    level 2: full series/parallel trees     (used to prove EQUIVALENT)
    R, C and L are always merged into one equivalent element.
    """
    def parallel(p, q):
        if p.kind in 'RCL':
            how = 'add' if p.kind == 'C' else 'reciprocal'
            return Edge(p.kind, p.a, p.b, p.body.joined(q.body, how))
        if level == 1:
            if p.body.gates() != q.body.gates():
                return None
            other = dict((x.gate, x) for x in q.body.leaves)
            leaves = [x.joined(other[x.gate], 'add') for x in p.body.leaves]
            return Edge(p.kind, p.a, p.b, Chain(leaves, p.body.mids))
        if p.body.key == q.body.key:
            return Edge(p.kind, p.a, p.b, expr_merge(p.body, q.body, 'add'))
        return Edge(p.kind, p.a, p.b, expr_join('P', p.body, q.body)) if level == 2 else None

    def series(p, q, mid):                            # p ends at mid, q starts at mid
        if p.kind in 'RCL':
            how = 'reciprocal' if p.kind == 'C' else 'add'
            return Edge(p.kind, p.a, q.b, p.body.joined(q.body, how))
        if level != 1:                                # at level 0 both gates are the same net
            return Edge(p.kind, p.a, q.b, expr_join('S', p.body, q.body))
        leaves, mids = list(p.body.leaves), p.body.mids + [mid] + q.body.mids
        for x in q.body.leaves:                       # same gate twice in a stack = one longer device
            same = [i for i, y in enumerate(leaves) if y.gate == x.gate]
            if same:
                leaves[same[0]] = leaves[same[0]].joined(x, 'reciprocal')
            else:
                leaves.append(x)
        return Edge(p.kind, p.a, q.b, Chain(leaves, mids[:len(leaves) - 1]))

    changed = True
    while changed:
        changed = False
        groups = OrderedDict()
        for e in edges:
            groups.setdefault((e.kind,) + tuple(sorted((e.a, e.b))), []).append(e)
        edges = []
        for group in groups.values():
            merged = []
            for e in group:
                if e.a != group[0].a:
                    e = e.flipped()
                for i, m in enumerate(merged):
                    joined = parallel(m, e)
                    if joined is not None:
                        merged[i], changed = joined, True
                        break
                else:
                    merged.append(e)
            edges.extend(merged)
        touching = OrderedDict()
        for e in edges:
            touching.setdefault(e.a, []).append(e)
            touching.setdefault(e.b, []).append(e)
        dead, new = set(), []
        for net, pair in touching.items():
            if net in fixed or len(pair) != 2:
                continue
            p, q = pair
            if p is q or p.kind != q.kind or id(p) in dead or id(q) in dead:
                continue
            if level == 0 and p.kind not in 'RCL' and p.body.key != q.body.key:
                continue
            p = p if p.b == net else p.flipped()
            q = q if q.a == net else q.flipped()
            if p.a == q.b:
                continue
            dead.update((id(pair[0]), id(pair[1])))
            new.append(series(p, q, net))
            changed = True
        edges = [e for e in edges if id(e) not in dead] + new
    if level == 2:                                    # parallel at the top is just separate branches
        out = []
        for e in edges:
            if isinstance(e.body, Expr) and e.body.op == 'P':
                out.extend(Edge(e.kind, e.a, e.b, k) for k in e.body.kids)
            else:
                out.append(e)
        edges = out
    return edges


class Circuit(object):
    """A cleaned, flattened subckt and the graph views made from it."""

    def __init__(self, name, path, ports, devs, cls, removed, raw_count):
        self.name, self.path, self.ports = name, path, ports
        self.devs, self.cls, self.removed, self.raw_count = devs, cls, removed, raw_count
        self._cache = {}
        self.fixed = set(ports) | set(n for n in cls if cls[n] != 'sig')
        for d in devs:
            if d.kind in ('N', 'P', 'M'):
                self.fixed.add(d.pins[1])
            elif d.kind not in ('R', 'C', 'L'):
                self.fixed.update(d.pins)
        self.n_mos = 0

    # -- reductions -------------------------------------------------------------------------
    def reduced(self, level):
        """(edges, other devices) at a reduction level, see reduce_network()."""
        key = ('reduced', level)
        if key not in self._cache:
            edges, others = [], OrderedDict()
            for d in self.devs:
                if d.kind in ('N', 'P', 'M'):
                    leaf = Leaf(d.pins[1], (d.name,), d.size)
                    body = Chain([leaf], []) if level == 1 else Expr('L', ('L', leaf.gate), (), leaf)
                    edges.append(Edge(d.kind, d.pins[0], d.pins[2], body))
                elif d.kind in ('R', 'C', 'L'):
                    edges.append(Edge(d.kind, d.pins[0], d.pins[1], Leaf(None, (d.name,), d.size)))
                else:
                    leaf = Leaf(None, (d.name,), d.size)
                    k = (d.kind, d.pins)
                    others[k] = others[k].joined(leaf, 'add') if k in others else leaf
            edges = reduce_network(edges, self.fixed, level)
            self._cache[key] = (edges, [(k[0], k[1], leaf) for k, leaf in others.items()])
        return self._cache[key]

    def graph(self, level, supplies=True):
        key = ('graph', level, supplies)
        if key not in self._cache:
            self._cache[key] = LabelledGraph(self, level, supplies)
        return self._cache[key]

    def view(self, stacked):
        key = ('view', stacked)
        if key not in self._cache:
            self._cache[key] = View(self, stacked)
        return self._cache[key]

    def flipped(self):
        """Same circuit with N and P (and supply and ground) swapped."""
        if 'flipped' not in self._cache:
            swap = {'N': 'P', 'P': 'N', 'QN': 'QP', 'QP': 'QN'}
            devs = []
            for d in self.devs:
                pins = d.pins[::-1] if d.kind == 'D' else d.pins
                devs.append(Dev(swap.get(d.kind, d.kind), d.name, pins, d.bulk, d.model, d.size))
            cls = dict((n, {'pwr': 'gnd', 'gnd': 'pwr'}.get(c, c)) for n, c in self.cls.items())
            other = Circuit(self.name, self.path, self.ports, devs, cls, self.removed, self.raw_count)
            self._cache['flipped'] = other
        return self._cache['flipped']


def build_circuit(sub, lib):
    """Flatten and clean one subckt."""
    cfg = lib.cfg
    devs, shorts = flatten(sub, lib)
    if cfg.ignore_rc:
        shorts += [d.pins for d in devs if d.kind in ('R', 'L')]
        devs = [d for d in devs if d.kind not in ('R', 'L', 'C')]
    raw_count = len(devs)
    ports = list(sub.ports)

    # wires: 0-ohm resistors, 0 V sources, .connect
    parent = {}

    def find(n):
        while parent.get(n, n) != n:
            n = parent[n]
        return n

    def rank(n):                                      # which name survives when nets are shorted
        return (0 if rail_by_name(n, cfg) else 1, 0 if n in ports else 1, len(n), n)

    for a, b in shorts:
        a, b = find(a), find(b)
        if a != b:
            keep, drop = sorted((a, b), key=rank)
            parent[drop] = keep
    for d in devs:
        d.pins = tuple(find(n) for n in d.pins)
        d.bulk = find(d.bulk) if d.bulk is not None else None
    ports = list(OrderedDict.fromkeys(find(p) for p in ports))

    if not ports:                                     # flat netlist: undriven nets act as the ports
        driven = set()
        for d in devs:
            driven.update((d.pins[0], d.pins[2]) if d.kind in ('N', 'P', 'M') else d.pins)
        count = Counter(n for d in devs for n in d.pins)
        ports = [n for n in count if n not in driven or count[n] == 1]

    cls = classify_nets(devs, ports, lib)
    for d in devs:                                    # MOS with an unknown model name: use its body tie
        if d.kind == 'M':
            tie = cls.get(d.bulk) or (rail_by_name(d.bulk, cfg) if d.bulk else None)
            d.kind = {'pwr': 'P', 'gnd': 'N'}.get(tie, 'M')
            if d.kind == 'M':
                lib.warn('cannot tell if model %s is NMOS or PMOS: use --map %s=n or =p' % (d.model, d.model))
    removed = Counter()
    if not cfg.keep_dummies:
        devs = remove_dummies(devs, set(ports), cls, removed)
    merge_finger_nodes(devs, set(ports), cls)
    devs = [d for d in devs if d.kind not in ('N', 'P', 'M') or d.pins[0] != d.pins[2]]
    circ = Circuit(sub.label, sub.path, ports, devs, cls, removed, raw_count)
    circ.n_mos = sum(len(e.body.leaves) for e in circ.reduced(1)[0] if isinstance(e.body, Chain))
    return circ


def classify_nets(devs, ports, lib):
    """Label every net 'pwr', 'gnd' or 'sig': by name first, then by which wells are tied to it."""
    n_bulk, p_bulk, gate, channel = Counter(), Counter(), Counter(), Counter()
    nets = OrderedDict()
    for d in devs:
        for n in d.pins:
            nets[n] = None
        if d.kind in ('N', 'P', 'M'):
            if d.pins[0] != d.pins[2] and d.pins[1] not in (d.pins[0], d.pins[2]):
                gate[d.pins[1]] += 1                  # real gates only: no decaps, no tied-off devices
            channel[d.pins[0]] += 1
            channel[d.pins[2]] += 1
            if d.bulk is not None:
                (n_bulk if d.kind == 'N' else p_bulk)[d.bulk] += d.kind != 'M'
    outside = set(ports) | lib.globals | USUAL_SUPPLIES
    outside.update(n for n in nets if n == '0' or n.endswith('!') or user_supply(n, lib.cfg))
    cls = dict((n, (rail_by_name(n, lib.cfg) if n in outside else None) or 'sig') for n in nets)
    for label, mine, other in (('gnd', n_bulk, p_bulk), ('pwr', p_bulk, n_bulk)):
        if label not in cls.values():                 # no telling name: use the well connections
            for n in nets:
                main = mine[n] * 2 > sum(mine.values())
                if n in outside and mine[n] and not other[n] and (main or channel[n] and not gate[n]):
                    cls[n] = label
    return cls


def merge_finger_nodes(devs, ports, cls):
    """Join stack nodes that are copies of each other because a stack was split into fingers.

    A node counts as hidden when only transistor channels touch it. Two hidden nodes are copies when the
    same gates lead from them to the same places, where 'same place' may again be a pair of copies.
    """
    links, busy = defaultdict(list), set(ports)
    for d in devs:
        if d.kind in ('N', 'P', 'M'):
            dr, g, s = d.pins
            busy.add(g)
            links[dr].append((d.kind, g, s))
            links[s].append((d.kind, g, dr))
        else:
            busy.update(d.pins)
    hidden = [n for n in links if n not in busy and cls.get(n, 'sig') == 'sig']
    if len(hidden) < 2:
        return
    group = dict((n, n) for n in links)
    for n in hidden:
        group[n] = 0
    count = 1
    while True:                                       # split the groups until they are consistent
        table = {}
        new = dict((n, table.setdefault((group[n], frozenset((k, g, group[o]) for k, g, o in links[n])),
                                        len(table))) for n in hidden)
        group.update(new)
        if len(table) == count:
            break
        count = len(table)
    first = {}
    rename = dict((n, first.setdefault(group[n], n)) for n in hidden)
    for d in devs:
        d.pins = tuple(rename.get(n, n) for n in d.pins)


def remove_dummies(devs, ports, cls, removed):
    """Drop devices that carry no signal: dummy fingers, tied-off devices, decaps, antenna diodes."""
    def drop(why):
        removed[why] += 1
        return None

    changed = True
    while changed:
        changed = False
        use = Counter(n for d in devs for n in d.pins)

        def floating(n):
            return use[n] == 1 and n not in ports and cls.get(n, 'sig') == 'sig'

        out = []
        for d in devs:
            keep = d
            if d.kind in ('N', 'P', 'M'):
                dr, g, s = d.pins
                if dr == s:                           # channel shorted: a MOS capacitor, or nothing
                    keep = drop('dummy transistor') if g == s else \
                        Dev('C', d.name, (g, s), None, d.model, None)
                elif floating(dr) or floating(s):
                    keep = drop('dummy transistor')
            elif d.kind in ('R', 'C', 'L', 'D'):
                if d.pins[0] == d.pins[1] or floating(d.pins[0]) or floating(d.pins[1]):
                    keep = drop('dangling ' + {'R': 'resistor', 'C': 'capacitor', 'L': 'inductor',
                                               'D': 'diode'}[d.kind])
            changed = changed or keep is not d
            if keep is not None:
                out.append(keep)
        devs = out

    def accessory(d):
        c = [cls.get(n, 'sig') for n in d.pins]
        if d.kind == 'N' and c[1] == 'gnd' or d.kind == 'P' and c[1] == 'pwr':
            return 'tied-off transistor'
        if d.kind == 'C' and c[0] != 'sig' and c[1] != 'sig':
            return 'decap'
        if d.kind == 'D' and (c[0] == 'gnd' or c[1] == 'pwr'):
            return 'antenna / clamp diode'
        return None

    # Only strip these from a working circuit. In an ESD clamp or a decap cell they are the circuit.
    core = [d for d in devs if accessory(d) is None]
    if sum(d.kind in ('N', 'P', 'M', 'QN', 'QP') for d in core) >= 2:
        for d in devs:
            if accessory(d):
                removed[accessory(d)] += 1
        if len(core) != len(devs):
            return remove_dummies(core, ports, cls, removed)
    return devs


# =============================================================================================
# 5. Exact graph tests: same graph?  one graph inside the other?
# =============================================================================================

class LabelledGraph(object):
    """Nodes: nets, transistors, stack groups. Edges: pins. adj[v] = {neighbour: pin labels}"""

    def __init__(self, circ, level, supplies):
        self.lab, self.adj, self.ref, self.exact = [], [], [], []
        self.net_id = {}
        edges, others = circ.reduced(level)
        ports = set(circ.ports)

        def node(label, ref, exact=True):
            self.lab.append(label)
            self.adj.append({})
            self.ref.append(ref)
            self.exact.append(exact)
            return len(self.lab) - 1

        def net(n):
            if n not in self.net_id:
                c = circ.cls.get(n, 'sig')
                inside = c == 'sig' and n not in ports
                self.net_id[n] = node('net:' + (c if supplies else '*'), n, inside)
            return self.net_id[n]

        def link(u, v, pin):
            label = tuple(sorted(self.adj[u].get(v, ()) + (pin,)))
            self.adj[u][v] = self.adj[v][u] = label

        def place(expr, kind):
            if expr.op == 'L':
                v = node(kind, expr.leaf)
                link(v, net(expr.leaf.gate), 'g')
                return v
            v = node(kind + ':' + expr.op, None)
            for k in expr.kids:
                link(v, place(k, kind), 'in')
            return v

        for e in edges:
            v = node(e.kind, e.body) if isinstance(e.body, Leaf) else place(e.body, e.kind)
            link(v, net(e.a), 'ch')
            link(v, net(e.b), 'ch')
        for kind, pins, leaf in others:
            v = node(kind, leaf)
            for i, p in enumerate(pins):
                link(v, net(p), 'p%d' % i)
        self.pin_count = [Counter(a.values()) for a in self.adj]
        self.device_count = Counter(l for l in self.lab if not l.startswith('net:'))
        self._certificate = None

    INTERN = {}

    def certificate(self):
        """Equal for equal graphs (Weisfeiler-Lehman colours). Used only to skip hopeless pairs."""
        if self._certificate is None:
            table = LabelledGraph.INTERN
            color = [table.setdefault(l, len(table)) for l in self.lab]
            for _ in range(6):
                color = [table.setdefault(
                    (color[v], tuple(sorted((l, color[u]) for u, l in self.adj[v].items()))), len(table))
                    for v in range(len(color))]
            self._certificate = tuple(sorted(Counter(color).items()))
        return self._certificate


class Undecided(Exception):
    """The search budget ran out before a proof was found."""


def find_isomorphism(A, B, budget=5000):
    """Node map A -> B if the graphs are the same, else None. Every map returned has been checked."""
    n = len(A.lab)
    if n != len(B.lab) or A.certificate() != B.certificate():
        return None
    adj = A.adj + [dict((u + n, l) for u, l in a.items()) for a in B.adj]
    names, steps = {}, [budget]
    start = [names.setdefault(l, len(names)) for l in A.lab + B.lab]

    def refine(color):
        count = len(set(color))
        while True:
            table = {}
            new = [table.setdefault((color[v], tuple(sorted((l, color[u]) for u, l in adj[v].items()))),
                                    len(table)) for v in range(2 * n)]
            if Counter(new[:n]) != Counter(new[n:]):
                return None
            if len(table) == count:
                return new
            count, color = len(table), new

    def solve(color):
        color = refine(color)
        if color is None:
            return None
        cells = defaultdict(lambda: ([], []))
        for v in range(2 * n):
            cells[color[v]][v >= n].append(v)
        open_cells = [c for c in cells.values() if len(c[0]) > 1]
        if not open_cells:
            return dict((a[0], b[0] - n) for a, b in cells.values())
        left, right = min(open_cells, key=lambda c: len(c[0]))
        for u in right:                               # symmetric parts: try each possible partner
            steps[0] -= 1
            if steps[0] < 0:
                raise Undecided()
            trial = list(color)
            trial[left[0]] = trial[u] = 2 * n + 1
            found = solve(trial)
            if found is not None:
                return found
        return None

    found = solve(start)
    if found is not None:
        for v, u in found.items():
            assert A.lab[v] == B.lab[u]
            assert dict((found[x], l) for x, l in A.adj[v].items()) == B.adj[u]
    return found


def find_embedding(P, T, relaxed=False, budget=20000):
    """Place graph P inside graph T, or return None.

    Internal nets of P must have exactly the same connections in T; ports and supplies may have more.
    relaxed=True also lets a supply of P land on a signal net of T (a gated or local supply).
    """
    if any(T.device_count[k] < c for k, c in P.device_count.items()):
        return None

    def fits(v, u):
        if P.lab[v] != T.lab[u]:
            if not (relaxed and P.lab[v] in ('net:pwr', 'net:gnd') and T.lab[u] == 'net:sig'):
                return False
        if P.exact[v]:
            return P.pin_count[v] == T.pin_count[u]
        return all(T.pin_count[u][l] >= c for l, c in P.pin_count[v].items())

    size = len(P.lab)
    room = [set(u for u in range(len(T.lab)) if fits(v, u)) for v in range(size)]
    changed = True
    while changed:                                    # drop places whose neighbourhood cannot fit
        changed = False
        for v in range(size):
            bad = [u for u in room[v] if any(
                not any(l == t and w in room[x] for w, t in T.adj[u].items())
                for x, l in P.adj[v].items())]
            if bad:
                room[v].difference_update(bad)
                changed = True
            if not room[v]:
                return None
    steps = [budget]

    def search(room, placed):
        if len(placed) == size:
            return placed
        v = min((x for x in range(size) if x not in placed), key=lambda x: (len(room[x]), x))
        for u in sorted(room[v]):
            steps[0] -= 1
            if steps[0] < 0:
                raise Undecided()
            new, near = list(room), P.adj[v]
            new[v] = {u}
            for x in range(size):
                if x == v or x in placed:
                    continue
                if x in near:
                    new[x] = set(w for w in room[x] if w != u and T.adj[u].get(w) == near[x])
                elif u in room[x]:
                    new[x] = room[x] - {u}
                if not new[x]:
                    break
            else:
                done = dict(placed)
                done[v] = u
                found = search(new, done)
                if found is not None:
                    return found
        return None

    found = search(room, {})
    if found is not None:
        assert len(set(found.values())) == size
        for v, u in found.items():
            for x, l in P.adj[v].items():
                assert T.adj[u].get(found[x]) == l
    return found


# =============================================================================================
# 6. Scoring near matches: the best pin-by-pin alignment
# =============================================================================================

class Item(object):
    """A conduction branch: one transistor, a stack between two nets, an R, a C, a diode ..."""
    __slots__ = ('kind', 'sym', 'pins', 'gates', 'leaves', 'total')


class View(object):
    """A circuit as a list of Items on numbered nets, ready for alignment.

    stacked=True : a series stack is one item, so stack order never matters.
    stacked=False: every transistor is its own item, so a tap on a stack node costs little.
    Both are scored and the better one counts.
    """

    def __init__(self, circ, stacked):
        self.items, self.names, self.cls, index = [], [], [], {}
        ports = set(circ.ports)

        def net(n):
            if n not in index:
                index[n] = len(self.names)
                self.names.append(n)
                self.cls.append(circ.cls.get(n, 'sig'))
            return index[n]

        def add(kind, sym, pins, leaves):
            it = Item()
            it.kind, it.sym, it.pins, it.leaves = kind, sym, tuple(net(p) for p in pins), leaves
            it.gates = tuple(net(x.gate) for x in leaves if x.gate is not None)
            self.items.append(it)

        edges, others = circ.reduced(1)
        for e in edges:
            if isinstance(e.body, Leaf):
                add(e.kind, True, (e.a, e.b), [e.body])
            elif stacked or len(e.body.leaves) == 1:
                add(e.kind, True, (e.a, e.b), e.body.leaves)
            else:
                stops = [e.a] + e.body.mids + [e.b]
                for i, leaf in enumerate(e.body.leaves):
                    add(e.kind, True, (stops[i], stops[i + 1]), [leaf])
        for kind, pins, leaf in others:
            add(kind, False, pins, [leaf])

        self.port = [n in ports for n in self.names]
        self.by_kind = defaultdict(list)
        self.touch = [defaultdict(list) for _ in self.names]      # net -> pin type -> items
        for i, it in enumerate(self.items):
            self.by_kind[it.kind].append(i)
            for k, p in enumerate(it.pins):
                self.touch[p][(it.kind, 'ch' if it.sym else k)].append(i)
            for g in it.gates:
                self.touch[g][(it.kind, 'g')].append(i)
        self.pins_on = [sum(len(v) for v in t.values()) for t in self.touch]
        self.wiring = [connections(c, c, n) for c, n in zip(self.cls, self.pins_on)]
        self.inner = [len(it.gates) - 1.0 for it in self.items if len(it.gates) > 1]
        self.total = sum(self.wiring) + sum(self.inner)


def connections(cls_a, cls_b, pins):
    """How many connections are kept when 'pins' pins sit together on one pair of matched nets.

    A signal net with k pins makes k-1 connections, so one lone pin proves nothing and counts zero.
    On a supply every pin counts, but only by RAIL_WEIGHT because any circuit has many of them.
    """
    if cls_a == cls_b:
        return RAIL_WEIGHT * pins if cls_a != 'sig' else max(0.0, pins - 1.0)
    if 'sig' in (cls_a, cls_b):                       # supply on one side only
        return 0.5 * min(RAIL_WEIGHT * pins, max(0.0, pins - 1.0))
    return 0.0


def upper_bound(E, C):
    """No alignment of these two views can keep more connections than this."""
    def overlap(a, b):
        return sum(min(x, y) for x, y in zip(sorted(a, reverse=True), sorted(b, reverse=True)))
    return overlap(E.wiring, C.wiring) + overlap(E.inner, C.inner)


def best_pairs(W):
    """Best one-to-one pairing of the rows and columns of W (largest total weight)."""
    if not W or not W[0]:
        return []
    if _lsa is not None:
        r, c = _lsa(_np.asarray(W), maximize=True)
        return list(zip(r.tolist(), c.tolist()))
    n, m = len(W), len(W[0])
    if n > m:
        return [(i, j) for j, i in best_pairs([list(col) for col in zip(*W)])]
    INF = float('inf')
    u, v, match = [0.0] * (n + 1), [0.0] * (m + 1), [0] * (m + 1)
    for i in range(1, n + 1):                         # Hungarian algorithm, shortest augmenting paths
        match[0], j0 = i, 0
        dist, prev, used = [INF] * (m + 1), [0] * (m + 1), [False] * (m + 1)
        while True:
            used[j0] = True
            row, base, delta, j1 = W[match[j0] - 1], u[match[j0]], INF, 0
            for j in range(1, m + 1):
                if not used[j]:
                    cost = -row[j - 1] - base - v[j]
                    if cost < dist[j]:
                        dist[j], prev[j] = cost, j0
                    if dist[j] < delta:
                        delta, j1 = dist[j], j
            for j in range(m + 1):
                if used[j]:
                    u[match[j]] += delta
                    v[j] -= delta
                else:
                    dist[j] -= delta
            j0 = j1
            if match[j0] == 0:
                break
        while j0:
            match[j0] = match[prev[j0]]
            j0 = prev[j0]
    return sorted((match[j] - 1, j - 1) for j in range(1, m + 1) if match[j])


class Aligner(object):
    """Searches for the net map and device map that make the most pins line up.

    1. A similarity score for every pair of nets and devices is spread through both graphs.
    2. From a promising device pair, the map grows outward along the wiring.
    3. The map is polished: best device pairing for the current nets, then best net pairing for the
       current devices, repeated until nothing improves (each step is an exact assignment problem).
    4. Steps 2-3 repeat from different starting pairs; the best map wins.
    """

    def __init__(self, E, C):
        self.E, self.C = E, C
        self.val = []                                 # value of one matched pin on each pair of nets
        for a, na in zip(E.cls, E.pins_on):
            row = []
            for b, nb in zip(C.cls, C.pins_on):
                k = min(na, nb)
                row.append(0.0 if a != b and 'sig' not in (a, b) else max(0.01, connections(a, b, k) / k))
            self.val.append(row)
        self.bound = upper_bound(E, C)
        self._similarity()

    # -- step 1 -----------------------------------------------------------------------------
    def _similarity(self, rounds=5):
        E, C, val = self.E, self.C, self.val
        base = []
        for n, tn in enumerate(E.touch):
            row = []
            for k, tk in enumerate(C.touch):
                if val[n][k] == 0.0:
                    row.append(0.0)
                    continue
                lo = hi = 0
                for label in set(tn) | set(tk):
                    a, b = len(tn.get(label, ())), len(tk.get(label, ()))
                    lo += min(a, b)
                    hi += max(a, b)
                same = 1.0 if E.cls[n] == C.cls[k] else 0.5
                row.append(same * (0.9 if E.port[n] != C.port[k] else 1.0) * (lo / float(hi) if hi else 1.0))
            base.append(row)
        Sn = [list(r) for r in base]
        Sb = [[0.0] * len(C.items) for _ in E.items]
        for step in range(rounds):
            for kind, rows in E.by_kind.items():
                cols = C.by_kind.get(kind, ())
                for i in rows:
                    e = E.items[i]
                    for j in cols:
                        c = C.items[j]
                        if e.sym:
                            a, b = e.pins
                            x, y = c.pins
                            s = max(Sn[a][x] + Sn[b][y], Sn[a][y] + Sn[b][x])
                            count = 2.0
                        else:
                            s = sum(Sn[p][q] for p, q in zip(e.pins, c.pins))
                            count = float(max(len(e.pins), len(c.pins)))
                        if e.gates:
                            if len(e.gates) == 1 and len(c.gates) == 1:
                                s += Sn[e.gates[0]][c.gates[0]]
                            else:
                                s += sum(sorted((max(Sn[g][h] for h in c.gates) for g in e.gates),
                                                reverse=True)[:len(c.gates)])
                            count += max(len(e.gates), len(c.gates))
                        Sb[i][j] = s / count
            if step == rounds - 1:
                break
            new = []
            for n, tn in enumerate(E.touch):
                row = []
                for k, tk in enumerate(C.touch):
                    if base[n][k] == 0.0 or E.cls[n] != 'sig' or C.cls[k] != 'sig':
                        row.append(base[n][k])
                        continue
                    got, total = 0.0, 0
                    for label in set(tn) | set(tk):
                        I, J = tn.get(label, ()), tk.get(label, ())
                        total += max(len(I), len(J))
                        if I and J:
                            if len(I) == 1 and len(J) == 1:
                                got += Sb[I[0]][J[0]]
                            else:
                                got += min(sum(max(Sb[i][j] for j in J) for i in I),
                                           sum(max(Sb[i][j] for i in I) for j in J))
                    row.append(base[n][k] * (0.3 + 0.7 * got / total))
                new.append(row)
            Sn = new
        self.Sn, self.Sb = Sn, Sb

    # -- value of pairing item i with item j under the net map nu ------------------------------
    def _gain(self, i, j, nu):
        e, c, val = self.E.items[i], self.C.items[j], self.val
        if e.sym:
            (a, b), (x, y) = e.pins, c.pins
            na, nb = nu[a], nu[b]
            g = max((val[a][x] if na == x else 0.0) + (val[b][y] if nb == y else 0.0),
                    (val[a][y] if na == y else 0.0) + (val[b][x] if nb == x else 0.0))
        else:
            g = sum(val[p][q] for p, q in zip(e.pins, c.pins) if nu[p] == q)
        for h in e.gates:
            if nu[h] in c.gates:
                g += val[h][nu[h]]
        return g + max(0, min(len(e.gates), len(c.gates)) - 1)

    # -- step 2 -----------------------------------------------------------------------------
    def _grow(self, seed, partial=None):
        """Grow a map outward from the pair 'seed', or from an existing partial map."""
        E, C, Sn, Sb, val = self.E, self.C, self.Sn, self.Sb, self.val
        nu, inv = [-1] * len(E.names), [-1] * len(C.names)
        beta, taken = [-1] * len(E.items), [False] * len(C.items)
        if partial is not None:
            nu, beta = list(partial[0]), list(partial[1])
            for p, q in enumerate(nu):
                if q != -1:
                    inv[q] = p
            for j in beta:
                if j != -1:
                    taken[j] = True
        else:
            for c in ('pwr', 'gnd'):                  # with one supply on each side there is no choice
                a = [n for n, x in enumerate(E.cls) if x == c]
                b = [n for n, x in enumerate(C.cls) if x == c]
                if len(a) == 1 and len(b) == 1:
                    nu[a[0]], inv[b[0]] = b[0], a[0]

        def pin(p, q):
            if nu[p] == q:
                return val[p][q]
            if nu[p] == -1 and inv[q] == -1:
                return 0.4 * val[p][q] * Sn[p][q]
            return -0.6

        def promise(i, j):
            """How good the pair looks now, and which pins would be tied together."""
            e, c = E.items[i], C.items[j]
            if e.sym:
                (a, b), (x, y) = e.pins, c.pins
                s1, s2 = pin(a, x) + pin(b, y), pin(a, y) + pin(b, x)
                s, ties = (s1, [(a, x), (b, y)]) if s1 >= s2 else (s2, [(a, y), (b, x)])
            else:
                ties = list(zip(e.pins, c.pins))
                s = sum(pin(p, q) for p, q in ties)
            open_e, open_c = set(e.gates), set(c.gates)
            for v, g, h in sorted(((pin(g, h), g, h) for g in e.gates for h in c.gates), reverse=True):
                if g in open_e and h in open_c:
                    open_e.discard(g)
                    open_c.discard(h)
                    ties.append((g, h))
                    s += v
            return s + 0.3 * Sb[i][j] + max(0, min(len(e.gates), len(c.gates)) - 1), ties

        heap = [(-99.0, seed[0], seed[1])] if seed else []
        while True:
            if not heap:                              # nothing adjacent left: jump to the best new pair
                best = None
                for kind, rows in E.by_kind.items():
                    for i in rows:
                        if beta[i] == -1:
                            for j in C.by_kind.get(kind, ()):
                                if not taken[j]:
                                    s = promise(i, j)[0]
                                    if s > 0 and (best is None or s > best[0]):
                                        best = (s, i, j)
                if best is None:
                    break
                heap = [(-best[0], best[1], best[2])]
            key, i, j = heapq.heappop(heap)
            if beta[i] != -1 or taken[j]:
                continue
            s, ties = promise(i, j)
            if key > -99.0 and s < -key - 1e-9:       # it got worse since it was queued
                if s > 0:
                    heapq.heappush(heap, (-s, i, j))
                continue
            beta[i], taken[j] = j, True
            fresh = []
            for p, q in ties:
                if nu[p] == -1 and inv[q] == -1 and val[p][q] > 0:
                    nu[p], inv[q] = q, p
                    fresh.append((p, q))
            for p, q in fresh:
                if E.cls[p] != 'sig' or C.cls[q] != 'sig':
                    continue
                for label, I in E.touch[p].items():
                    for i2 in I:
                        if beta[i2] == -1:
                            for j2 in C.touch[q].get(label, ()):
                                if not taken[j2]:
                                    s = promise(i2, j2)[0]
                                    if s > 0:
                                        heapq.heappush(heap, (-s, i2, j2))
        return nu, beta

    # -- step 3 -----------------------------------------------------------------------------
    def _pair_items(self, nu):
        beta = [-1] * len(self.E.items)
        for kind, rows in self.E.by_kind.items():
            cols = self.C.by_kind.get(kind)
            if cols:
                W = [[self._gain(i, j, nu) + 1e-3 * self.Sb[i][j] for j in cols] for i in rows]
                for r, c in best_pairs(W):
                    if self._gain(rows[r], cols[c], nu) > 0:
                        beta[rows[r]] = cols[c]
        return beta

    def _shared_pins(self, beta):
        """For each pair of nets: how many matched pins would sit on it."""
        votes = Counter()
        for i, j in enumerate(beta):
            if j == -1:
                continue
            e, c = self.E.items[i], self.C.items[j]
            if e.sym:
                votes.update((p, q) for p in e.pins for q in c.pins)
            else:
                votes.update(zip(e.pins, c.pins))
            votes.update((g, h) for g in e.gates for h in c.gates)
        return votes

    def _pair_nets(self, beta):
        votes = self._shared_pins(beta)
        rows, cols = sorted(set(p for p, q in votes)), sorted(set(q for p, q in votes))
        W = [[0.0] * len(cols) for _ in rows]
        r_of, c_of = dict((p, i) for i, p in enumerate(rows)), dict((q, i) for i, q in enumerate(cols))
        for (p, q), k in votes.items():
            if self.val[p][q] > 0:
                W[r_of[p]][c_of[q]] = connections(self.E.cls[p], self.C.cls[q], k) + 0.01 * k \
                    + 1e-3 * self.Sn[p][q]
        nu = [-1] * len(self.E.names)
        for r, c in best_pairs(W):
            if W[r][c] > 0:
                nu[rows[r]] = cols[c]
        return nu

    def matched(self, nu, beta):
        """Connections of the example that survive in the candidate under this map."""
        votes = self._shared_pins(beta)
        kept = sum(connections(self.E.cls[p], self.C.cls[q], votes[p, q]) for p, q in enumerate(nu) if q != -1)
        return kept + sum(max(0, min(len(self.E.items[i].gates), len(self.C.items[j].gates)) - 1)
                          for i, j in enumerate(beta) if j != -1)

    def _polish(self, nu, beta):
        best = (self.matched(nu, beta), nu, beta)
        while True:
            beta = self._pair_items(nu)
            nu = self._pair_nets(beta)
            m = self.matched(nu, beta)
            if m <= best[0] + 1e-9:
                return best
            best = (m, nu, beta)

    # -- step 4 -----------------------------------------------------------------------------
    def run(self, starts=8, kicks=0):
        """Returns (connections kept, net map, item map)."""
        pairs = [(i, j) for kind, rows in self.E.by_kind.items()
                 for i in rows for j in self.C.by_kind.get(kind, ())]
        pairs.sort(key=lambda p: (-self.Sb[p[0]][p[1]], p))
        best = (0.0, [-1] * len(self.E.names), [-1] * len(self.E.items))
        used = set()
        for _ in range(starts):                       # next start: a good pair the best map does not use
            seed = next((p for p in pairs if p not in used and best[2][p[0]] != p[1]), None)
            if seed is None:
                break
            used.add(seed)
            found = self._polish(*self._grow(seed))
            if found[0] > best[0] + 1e-9:
                best = found
            if best[0] >= self.bound - 1e-9:          # cannot be beaten
                return best
        rng = random.Random(1)                        # fixed seed: same input, same answer
        for _ in range(kicks):
            found = self._polish(*self._grow(None, self._loosen(best, rng)))
            if found[0] > best[0] + 1e-9:
                best = found
            if best[0] >= self.bound - 1e-9:
                break
        return best

    def _loosen(self, best, rng):
        """Forget part of a map: everything around one device, preferably where pins do not line up."""
        nu, beta = list(best[1]), list(best[2])
        E = self.E
        weak = [i for i, it in enumerate(E.items) if beta[i] == -1 or
                self._gain(i, beta[i], nu) < sum(max(self.val[p]) for p in it.pins + it.gates) - 1e-9]
        centre = rng.choice(weak) if weak and rng.random() < 0.8 else rng.randrange(len(E.items))
        near = {centre}
        for n in E.items[centre].pins + E.items[centre].gates:
            if E.cls[n] == 'sig':
                near.update(i for users in E.touch[n].values() for i in users)
        for i in near:
            if i == centre or rng.random() < 0.7:
                beta[i] = -1
                for n in E.items[i].pins + E.items[i].gates:
                    if E.cls[n] == 'sig' or rng.random() < 0.2:
                        nu[n] = -1
        return nu, beta


# =============================================================================================
# 7. One example against one candidate
# =============================================================================================

KIND_TEXT = {'N': 'NMOS', 'P': 'PMOS', 'R': 'resistor', 'C': 'capacitor', 'L': 'inductor', 'D': 'diode',
             'QN': 'NPN', 'QP': 'PNP', 'M': 'MOS'}
PROVEN_SAME = ('IDENTICAL', 'EQUIVALENT')


class Match(object):
    """The result for one (example, candidate) pair."""

    def __init__(self, example, candidate):
        self.example, self.candidate = example.name, candidate.name
        self.verdict, self.score = 'SIMILAR', 0.0     # score = average of the next two, 0..100
        self.coverage = 0.0                           # share of the example's wiring found in the candidate
        self.purity = 0.0                             # share of the candidate's wiring the example explains
        self.kept = 0.0                               # number of connections the two have in common
        self.swapped = False                          # matched with N and P exchanged
        self.skipped = False                          # provably below the minimum score, not aligned
        self.nets = OrderedDict()                     # example net -> candidate net
        self.pairs = []                               # (kind, example device, candidate device)
        self.size = None                              # W/L (and R, C) agreement 0..1, for tie-breaks
        self.extra, self.missing, self.rewired, self.notes = [], [], [], []

    def rank_key(self):
        proof = {'IDENTICAL': 2, 'EQUIVALENT': 1}.get(self.verdict, 0)
        return (self.skipped, -round(self.score, 1), -proof, -(self.size or 0.0), self.candidate, self.example)

    def worth_showing(self, cfg):
        """Good score, or a proven copy of a non-trivial example inside a much larger block."""
        return not self.skipped and (self.score >= cfg.min_score or
                                     self.verdict == 'CONTAINS' and self.kept >= cfg.evidence)

    def title(self):
        return self.verdict + (' (N/P swapped)' if self.swapped else '')

    def summary(self):
        """One line on what is different."""
        parts = [t % len(x) for t, x in (('%d extra', self.extra), ('%d missing', self.missing),
                                         ('%d rewired', self.rewired)) if x]
        if self.verdict in PROVEN_SAME:
            return 'same circuit' + (' with NMOS and PMOS exchanged' if self.swapped else '')
        return ', '.join(parts) or 'same devices, small wiring differences'


def leaf_text(kind, leaf):
    return '%s %s%s' % (KIND_TEXT.get(kind, kind[2:] if kind.startswith('X:') else kind), leaf.label(),
                        ' (gate %s)' % leaf.gate if leaf.gate is not None else '')


def prove(ex, ca, m):
    """Run the exact tests, strongest claim first. Returns True and fills in m if one succeeds."""

    def record(A, B, found, verdict):
        m.verdict = verdict
        for v, u in found.items():
            if A.lab[v].startswith('net:'):
                m.nets[A.ref[v]] = B.ref[u]
            elif isinstance(A.ref[v], Leaf):
                m.pairs.append((A.lab[v], A.ref[v], B.ref[u]))

    def leftovers(G, used):
        return [leaf_text(G.lab[v], G.ref[v]) for v in range(len(G.lab))
                if isinstance(G.ref[v], Leaf) and v not in used]

    we, wc = ex.view(True).total or 1.0, ca.view(True).total or 1.0
    for level, supplies, verdict in ((0, True, 'IDENTICAL'), (2, True, 'EQUIVALENT'),
                                     (0, False, 'EQUIVALENT'), (2, False, 'EQUIVALENT')):
        A, B = ex.graph(level, supplies), ca.graph(level, supplies)
        try:
            found = find_isomorphism(A, B)
        except Undecided:
            m.notes.append('the exact test ran out of its search budget')
            continue
        if found is not None:
            record(A, B, found, verdict)
            m.coverage, m.purity, m.kept = 1.0, 1.0, we
            if level == 2:
                m.notes.append('the order inside at least one series stack differs')
            if not supplies:
                m.notes.append('supplies were not recognised the same way on both sides: check the net map')
            return True
    for small, big, verdict in ((ex, ca, 'CONTAINS'), (ca, ex, 'PART OF')):
        if len(small.view(True).items) < 2:
            continue
        for relaxed in (False, True):
            for level in (0, 2):
                P, T = small.graph(level), big.graph(level)
                try:
                    found = find_embedding(P, T, relaxed)
                except Undecided:
                    m.notes.append('the containment test ran out of its search budget')
                    continue
                if found is None:
                    continue
                if verdict == 'CONTAINS':
                    record(P, T, found, verdict)
                    m.extra = leftovers(T, set(found.values()))
                else:
                    record(T, P, dict((u, v) for v, u in found.items()), verdict)
                    m.missing = leftovers(T, set(found.values()))
                m.kept = min(we, wc)
                m.coverage, m.purity = m.kept / we, m.kept / wc
                if relaxed:
                    m.notes.append('the shared part runs from a gated or local supply')
                return True
    return False


def align(ex, ca, m, cfg, floor, kicks=0):
    """Score a pair that is not the same circuit. Fills in m."""
    best, limit = None, 0.0
    layered = any(len(i.gates) > 1 for c in (ex, ca) for i in c.view(True).items)
    for stacked in ((True, False) if layered else (True,)):
        E, C = ex.view(stacked), ca.view(stacked)
        if not E.total or not C.total:
            continue
        top = upper_bound(E, C)
        top = 50 * (top / E.total + top / C.total)
        limit = max(limit, top)
        if top < floor or (best is not None and top <= best[0]):
            continue                                  # proven: cannot reach the floor / the best so far
        a = Aligner(E, C)
        got, nu, beta = a.run(cfg.starts, kicks)
        score = 50 * (got / E.total + got / C.total)
        if best is None or score > best[0]:
            best = (score, got, nu, beta, E, C)
    if best is None:
        m.verdict, m.skipped, m.score = 'NO MATCH', True, limit
        return
    score, got, nu, beta, E, C = best
    m.coverage, m.purity, m.kept = got / E.total, got / C.total, got
    m.nets = OrderedDict((E.names[p], C.names[q]) for p, q in enumerate(nu) if q != -1)
    for i, e in enumerate(E.items):
        if beta[i] == -1:
            m.missing.extend(leaf_text(e.kind, x) for x in e.leaves)
            continue
        c = C.items[beta[i]]
        want = [m.nets.get(E.names[p], '(no counterpart)') for p in e.pins]
        have = [C.names[q] for q in c.pins]
        left, right = list(e.leaves), list(c.leaves)
        for x in list(left):                          # inside a stack, pair transistors by gate net
            partner = [y for y in right if x.gate is not None and y.gate == m.nets.get(x.gate)]
            if partner:
                m.pairs.append((e.kind, x, partner[0]))
                left.remove(x)
                right.remove(partner[0])
        for x, y in zip(list(left), list(right)):
            m.pairs.append((e.kind, x, y))
            if x.gate is not None:
                m.rewired.append('%s = %s: its gate is %s, the example would put it on %s' % (
                    x.label(), y.label(), y.gate, m.nets.get(x.gate, 'a net with no counterpart')))
            left.remove(x)
            right.remove(y)
        m.missing.extend(leaf_text(e.kind, x) + ', in series' for x in left)
        m.extra.extend(leaf_text(e.kind, y) + ', in series' for y in right)
        same = sorted(want) == sorted(have) if e.sym else want == have
        if not same:
            m.rewired.append('%s = %s: connects %s, the example would give %s' % (
                e.leaves[0].label(), c.leaves[0].label(), ' - '.join(have), ' - '.join(want)))
    used = set(beta)
    for j, c in enumerate(C.items):
        if j not in used:
            m.extra.extend(leaf_text(c.kind, y) for y in c.leaves)


def compare(ex, ca, cfg, floor=0.0, kicks=0):
    """Everything about one pair: verdict, score, net map, device map, differences."""
    def one(example, floor):
        m = Match(ex, ca)
        if not prove(example, ca, m):
            align(example, ca, m, cfg, floor, kicks)
        if not m.skipped:
            m.score = 50 * (m.coverage + m.purity)
            if m.verdict not in PROVEN_SAME:
                m.score = min(m.score, 99.0)
        sizes = [min(x.size, y.size) / max(x.size, y.size) for _, x, y in m.pairs if x.size and y.size]
        m.size = sum(sizes) / len(sizes) if sizes else None
        m.pairs = [(KIND_TEXT.get(k, k), x.label(), y.label()) for k, x, y in m.pairs]
        return m

    best = one(ex, floor)
    if cfg.polarity and best.verdict not in PROVEN_SAME:
        other = one(ex.flipped(), max(floor, best.score if not best.skipped else 0.0) / POLARITY_FACTOR)
        other.swapped = True
        other.score *= POLARITY_FACTOR
        if not other.skipped and (best.skipped or other.score > best.score + 0.05):
            other.notes.append('matches with NMOS and PMOS exchanged')
            best = other
    return best


# =============================================================================================
# 8. All examples against all candidates
# =============================================================================================

_JOB = {}


def _compare_index(task):
    i, j, floor, kicks = task
    return i, j, kicks, compare(_JOB['ex'][i], _JOB['ca'][j], _JOB['cfg'], floor, kicks)


def match_all(examples, candidates, cfg, jobs=1, progress=None):
    """Compare every example with every candidate. Returns {(example no, candidate no): Match}.

    First pass: every pair. A pair is skipped only when an upper bound proves it cannot reach
    cfg.min_score. Second pass: the pairs that decide the ranking are searched again, harder.
    """
    _JOB.update(ex=examples, ca=candidates, cfg=cfg)
    pool = None
    if jobs > 1:
        import multiprocessing
        if 'fork' in multiprocessing.get_all_start_methods():
            pool = multiprocessing.get_context('fork').Pool(jobs)
    table = {}

    def run(tasks, stage):
        stream = pool.imap_unordered(_compare_index, tasks, chunksize=8) if pool else map(_compare_index, tasks)
        for n, (i, j, kicks, m) in enumerate(stream, 1):
            if (i, j) not in table or m.score > table[i, j].score:
                table[i, j] = m
            if progress:
                progress(stage, n, len(tasks))

    try:
        run([(i, j, cfg.min_score, 0) for j in range(len(candidates)) for i in range(len(examples))], 1)
        again = set()
        for j in range(len(candidates)):
            again.update(sorted(((i, j) for i in range(len(examples))), key=lambda k: table[k].rank_key())[:3])
        for i in range(len(examples)):
            again.update(sorted(((i, j) for j in range(len(candidates))), key=lambda k: table[k].rank_key())[:5])
        run([(i, j, cfg.min_score, cfg.kicks) for i, j in sorted(again)
             if table[i, j].verdict == 'SIMILAR' and not table[i, j].skipped], 2)
    finally:
        if pool:
            pool.terminate()
    return table


class Decision(object):
    """For one candidate: its best example, the runner-up, and what to do with it."""

    def __init__(self, ranked, cfg):
        self.best = ranked[0]
        self.second = ranked[1] if len(ranked) > 1 else None
        lead = self.best.score - (self.second.score if self.second else 0.0)
        if self.best.verdict in PROVEN_SAME and not self.best.swapped:
            self.status = 'SAME'
        elif self.best.score >= cfg.accept and lead >= cfg.margin and self.best.kept >= cfg.evidence:
            self.status = 'LIKELY'
        elif self.best.worth_showing(cfg):
            self.status = 'REVIEW'
        else:
            self.status = 'NO MATCH'


STATUS_HELP = OrderedDict([
    ('SAME', 'proven to be the same circuit as the example'),
    ('LIKELY', 'a variant of the example: high score and a clear lead over the other examples'),
    ('REVIEW', 'related, or an example sitting inside a bigger block: look at the listed differences'),
    ('NO MATCH', 'nothing in the example set is close')])


def decide(table, n_examples, n_candidates, cfg):
    """Returns (per candidate Decision list, per example ranked Match list)."""
    by_candidate = [Decision(sorted((table[i, j] for i in range(n_examples)), key=Match.rank_key), cfg)
                    for j in range(n_candidates)]
    by_example = []
    for i in range(n_examples):
        ranked = [table[i, j] for j in range(n_candidates)]
        by_example.append(sorted((m for m in ranked if m.worth_showing(cfg)), key=Match.rank_key))
    return by_candidate, by_example


# =============================================================================================
# 9. Reports
# =============================================================================================

def collect(paths):
    """Expand folders and wildcards into a list of netlist files."""
    files = []
    for p in paths:
        if os.path.isdir(p):
            for folder, _, names in sorted(os.walk(p)):
                files += [os.path.join(folder, n) for n in sorted(names)
                          if n.lower().endswith(('.sp', '.spi', '.spice', '.cir', '.ckt', '.net', '.cdl',
                                                 '.sub', '.subckt', '.inc', '.hsp', '.hspice', '.txt'))]
        else:
            files += sorted(glob.glob(p)) or [p]
    return files


def load(paths, extra, cfg, what, tops_only=False):
    """Read files and build one Circuit per subckt. Returns (circuits, Netlist, skipped list).

    tops_only: leave out subckts that another one calls (an inverter inside an example is not an example).
    """
    lib = Netlist(cfg)
    files = collect(paths)
    if not files:
        sys.exit('No netlist files found for the %s: %s' % (what, ' '.join(paths)))
    for path in files:
        try:
            lib.read_file(path)
        except (IOError, OSError) as err:
            sys.exit('Cannot read %s: %s' % (path, err))
    wanted = list(lib.subckts)
    for path in collect(extra):                       # library cells: used for flattening only
        lib.read_file(path)
    if tops_only:
        called = set(id(s.scope.get(c.words[-1]) or lib.by_name.get(c.words[-1]))
                     for s in wanted for c in s.cards if c.letter == 'x' and c.words)
        cells = [s.label for s in wanted if id(s) in called]
        wanted = [s for s in wanted if id(s) not in called]
        if cells:
            lib.warn('used as cells, not as examples (--all-examples to include them): ' + ', '.join(cells[:12]) +
                     (' ...' if len(cells) > 12 else ''))
    circuits, skipped = [], []
    for sub in wanted:
        if mos_by_name(sub.name) and is_wrapper(sub):
            continue                                  # a PDK device model, not a circuit
        try:
            c = build_circuit(sub, lib)
        except TooBig:
            skipped.append((sub.label, 'more than %d devices, raise --max-devices' % cfg.max_devices))
            continue
        if c.view(True).total:
            circuits.append(c)
        else:
            skipped.append((sub.label, 'no connected devices found'))
    return circuits, lib, skipped


def describe(c):
    """How the tool sees a circuit: a quick way to check that a netlist was read correctly."""
    kinds = Counter(d.kind for d in c.devs)
    print('%s   (%s)' % (c.name, c.path))
    print('  ports     %s' % ' '.join(c.ports))
    print('  supplies  %s' % (' '.join('%s=%s' % (n, 'power' if k == 'pwr' else 'ground')
                                       for n, k in sorted(c.cls.items()) if k != 'sig') or 'none recognised'))
    print('  devices   %d in the netlist, %s after clean-up' % (
        c.raw_count, ', '.join('%d %s' % (n, KIND_TEXT.get(k, k)) for k, n in sorted(kinds.items()))))
    if c.removed:
        print('  ignored   %s' % ', '.join('%d %s' % (n, k) for k, n in c.removed.items()))
    print('  branches between nets (transistors in one bracket are in series)')
    edges, others = c.reduced(1)
    for e in edges:
        if isinstance(e.body, Leaf):
            print('    %-9s %s - %s   %s' % (KIND_TEXT[e.kind], e.a, e.b, e.body.label()))
        else:
            print('    %-9s %s - %s   gates [%s]   %s' % (
                KIND_TEXT[e.kind], e.a, e.b, ', '.join(x.gate for x in e.body.leaves),
                '; '.join(x.label() for x in e.body.leaves)))
    for kind, pins, leaf in others:
        print('    %-9s %s   %s' % (KIND_TEXT.get(kind, kind), ' '.join(pins), leaf.label()))


def print_report(examples, candidates, by_candidate, by_example, top):
    size = dict((c.name, c.n_mos) for c in examples + candidates)
    best = dict((d.best.candidate, d.best.example) for d in by_candidate)
    print('\nBEST CANDIDATES FOR EACH EXAMPLE')
    for ex, ranked in zip(examples, by_example):
        print('\n%s  (%d transistors)' % (ex.name, ex.n_mos))
        if not ranked:
            print('    no candidate above the minimum score')
        for n, m in enumerate(ranked[:top], 1):
            other = '' if best[m.candidate] == m.example else '   (closer to %s)' % best[m.candidate]
            print('  %2d. %-28s %5.1f  %-26s %s%s' % (n, m.candidate[:28], m.score, m.title(), m.summary(), other))
    print('\nBEST EXAMPLE FOR EACH CANDIDATE')
    print('  %-28s %4s  %-9s %-24s %5s  %-26s %s' % ('candidate', 'MOS', 'status', 'best example', 'score',
                                                     'verdict', 'runner-up'))
    for c, d in zip(candidates, by_candidate):
        if d.status == 'NO MATCH':
            print('  %-28s %4d  %-9s %-24s' % (c.name[:28], size[c.name], d.status, '-'))
            continue
        second = '-' if d.second is None or d.second.skipped else '%s %.1f' % (d.second.example, d.second.score)
        print('  %-28s %4d  %-9s %-24s %5.1f  %-26s %s' % (
            c.name[:28], size[c.name], d.status, d.best.example[:24], d.best.score, d.best.title(), second))


def write_csv(path, candidates, by_candidate, by_example):
    files = dict((c.name, c.path) for c in candidates)
    status = dict((d.best.candidate, d) for d in by_candidate)
    with open(path, 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['example', 'rank', 'candidate', 'verdict', 'np_swapped', 'score', 'example_found_pct',
                    'candidate_explained_pct', 'size_match_pct', 'extra', 'missing', 'rewired',
                    'best_example_for_candidate', 'status_of_candidate', 'notes', 'file'])
        for ranked in by_example:
            for n, m in enumerate(ranked, 1):
                d = status[m.candidate]
                w.writerow([m.example, n, m.candidate, m.verdict, 'yes' if m.swapped else 'no',
                            '%.1f' % m.score, '%.1f' % (100 * m.coverage), '%.1f' % (100 * m.purity),
                            '' if m.size is None else '%.0f' % (100 * m.size), len(m.extra), len(m.missing),
                            len(m.rewired), d.best.example, d.status, '; '.join(m.notes), files[m.candidate]])


PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Subckt match report</title>
<style>
:root{--bg:#fafaf8;--card:#fff;--fg:#1b1d20;--dim:#5d6166;--line:#dcddd9;
 --same:#14663a;--likely:#1a569a;--review:#865500;--none:#5d6166}
@media (prefers-color-scheme:dark){:root{--bg:#141517;--card:#1c1e21;--fg:#e9e9e6;--dim:#a3a7ac;--line:#34373b;
 --same:#74d19a;--likely:#86b9f3;--review:#e6b75f;--none:#a3a7ac}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
main{max-width:1040px;margin:0 auto;padding:28px 16px 72px}
h1{font-size:1.6rem;margin:0 0 4px}h2{font-size:1.25rem;margin:40px 0 12px}
h3{font-size:1.02rem;margin:0;padding:10px 14px;border-bottom:1px solid var(--line)}
h4{font-size:.85rem;margin:14px 0 4px;color:var(--dim);font-weight:600}
p{margin:4px 0}.dim,small{color:var(--dim);font-weight:400}
code,.n{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:.88em;overflow-wrap:anywhere}
.key{list-style:none;padding:0;margin:16px 0}.key li{margin:6px 0}
.s{font-weight:650;white-space:nowrap}.SAME{color:var(--same)}.LIKELY{color:var(--likely)}
.REVIEW{color:var(--review)}.NONE{color:var(--none)}
.ex{background:var(--card);border:1px solid var(--line);border-radius:8px;margin:14px 0;overflow:hidden}
details+details{border-top:1px solid var(--line)}
summary{cursor:pointer;padding:9px 14px;display:grid;
 grid-template-columns:.8em 3em minmax(8em,1fr) minmax(13em,1.3fr) 2fr;gap:2px 12px;align-items:baseline}
summary::-webkit-details-marker{display:none}summary:hover{background:var(--bg)}
summary::before{content:"\\25B8";color:var(--dim)}details[open]>summary::before{content:"\\25BE"}
summary:focus-visible{outline:2px solid var(--likely);outline-offset:-2px}
.v{text-align:right;font-variant-numeric:tabular-nums}.body{padding:0 14px 14px 14px}
.body ul{margin:4px 0;padding-left:20px}.pairs{display:flex;flex-wrap:wrap;gap:2px 22px}
.wrap{overflow-x:auto;background:var(--card);border:1px solid var(--line);border-radius:8px}
table{border-collapse:collapse;width:100%;font-size:.93rem}th,td{text-align:left;padding:7px 12px;border-top:1px solid var(--line);
 vertical-align:top;white-space:nowrap}th{border-top:0;color:var(--dim);font-weight:600}td.v,th.v{text-align:right}
input{font:inherit;padding:8px 12px;width:100%;max-width:360px;margin:0 0 12px;border:1px solid var(--line);border-radius:6px;
 background:var(--card);color:var(--fg)}
@media (max-width:640px){summary{grid-template-columns:.8em 3em 1fr}summary .d,summary .t{grid-column:3}}
</style></head><body><main>
"""

SCRIPT = """<script>
document.getElementById('find').addEventListener('input',function(){var q=this.value.toLowerCase();
document.querySelectorAll('#cand tr').forEach(function(r){r.hidden=r.textContent.toLowerCase().indexOf(q)<0})});
</script></main></body></html>
"""


def write_html(path, examples, candidates, by_candidate, by_example, top, cfg):
    import html
    esc = html.escape
    best = dict((d.best.candidate, d) for d in by_candidate)
    count = Counter(d.status for d in by_candidate)
    css = {'NO MATCH': 'NONE'}
    out = [PAGE, '<h1>Subckt match report</h1><p class="dim">%d candidates compared with %d examples</p>' % (
        len(candidates), len(examples)), '<ul class="key">']
    for name, text in STATUS_HELP.items():
        out.append('<li><span class="s %s">%d %s</span> &nbsp;%s</li>' % (
            css.get(name, name), count[name], name, esc(text)))
    out.append('</ul><h2>Best candidates for each example</h2><p class="dim">Score 100 means the same circuit. '
               'It is the average of two shares: how much of the example\'s wiring is found in the candidate, and '
               'how much of the candidate\'s wiring the example explains. Open a row for the evidence.</p>')
    for ex, ranked in zip(examples, by_example):
        out.append('<section class="ex"><h3>%s <small>%d transistors</small></h3>' % (esc(ex.name), ex.n_mos))
        if not ranked:
            out.append('<p class="dim" style="padding:9px 14px">No candidate reaches the minimum score.</p>')
        for m in ranked[:top]:
            d = best[m.candidate]
            mine = d.best.example == m.example
            tag = '<b class="s %s">%s</b> ' % (css.get(d.status, d.status), d.status) if mine else ''
            note = m.summary() if mine else '%s; closer to %s' % (m.summary(), d.best.example)
            out.append('<details><summary><span class="v">%.1f</span><code>%s</code><span class="t">%s%s</span>'
                       '<span class="d dim">%s</span></summary><div class="body">' % (
                           m.score, esc(m.candidate), tag, esc(m.title()), esc(note)))
            out.append('<p class="dim">%.0f%% of the example found, %.0f%% of the candidate explained%s</p>' % (
                100 * m.coverage, 100 * m.purity,
                '' if m.size is None else ', device sizes agree to %.0f%%' % (100 * m.size)))
            for title, items in (('Notes', m.notes), ('Extra in the candidate', m.extra),
                                 ('Missing in the candidate', m.missing), ('Connected differently', m.rewired)):
                if items:
                    out.append('<h4>%s</h4><ul>%s</ul>' % (title, ''.join('<li>%s</li>' % esc(x) for x in items)))
            ports = [n for n in ex.ports if n in m.nets]
            inner = [n for n in m.nets if n not in ports]
            for title, nets in (('Ports: example = candidate', ports), ('Internal nets', inner)):
                if nets:
                    out.append('<h4>%s</h4><div class="pairs n">%s</div>' % (title, ''.join(
                        '<span>%s = %s</span>' % (esc(n), esc(m.nets[n])) for n in nets)))
            if m.pairs:
                out.append('<h4>Devices: example = candidate</h4><div class="pairs n">%s</div>' % ''.join(
                    '<span>%s = %s</span>' % (esc(x), esc(y)) for _, x, y in m.pairs))
            out.append('</div></details>')
        out.append('</section>')
    out.append('<h2>Best example for each candidate</h2><label class="dim" for="find">Filter</label><br>'
               '<input id="find" placeholder="name, status or verdict"><div class="wrap"><table><thead><tr>'
               '<th>Candidate</th><th>Status</th><th>Best example</th><th class="v">Score</th><th>Verdict</th>'
               '<th>Runner-up</th><th class="v">MOS</th></tr></thead><tbody id="cand">')
    for c, d in zip(candidates, by_candidate):
        none = d.status == 'NO MATCH'
        second = '' if none or d.second is None else 'below %g' % cfg.min_score if d.second.skipped \
            else '%s %.1f' % (d.second.example, d.second.score)
        out.append('<tr><td><code>%s</code></td><td class="s %s">%s</td><td>%s</td><td class="v">%s</td>'
                   '<td>%s</td><td class="dim">%s</td><td class="v">%d</td></tr>' % (
                       esc(c.name), css.get(d.status, d.status), d.status, '' if none else esc(d.best.example),
                       '' if none else '%.1f' % d.best.score, '' if none else esc(d.best.title()),
                       esc(second), c.n_mos))
    out.append('</tbody></table></div>' + SCRIPT)
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(out))



def as_dict(m):
    return OrderedDict([
        ('example', m.example), ('candidate', m.candidate), ('verdict', m.verdict), ('np_swapped', m.swapped),
        ('score', round(m.score, 1)), ('example_found', round(m.coverage, 3)),
        ('candidate_explained', round(m.purity, 3)), ('size_match', None if m.size is None else round(m.size, 2)),
        ('net_map', m.nets), ('device_map', [list(p) for p in m.pairs]), ('extra_in_candidate', m.extra),
        ('missing_in_candidate', m.missing), ('rewired', m.rewired), ('notes', m.notes)])


def write_json(path, by_candidate, by_example, top):
    data = OrderedDict([
        ('candidates', [OrderedDict([('candidate', d.best.candidate), ('status', d.status),
                                     ('best', None if d.status == 'NO MATCH' else as_dict(d.best)),
                                     ('runner_up', None if d.second is None or d.second.skipped else
                                      OrderedDict([('example', d.second.example), ('verdict', d.second.verdict),
                                                   ('score', round(d.second.score, 1))]))])
                        for d in by_candidate]),
        ('examples', [OrderedDict([('example', r[0].example), ('ranking', [as_dict(m) for m in r[:top]])])
                      for r in by_example if r])])
    with open(path, 'w') as f:
        json.dump(data, f, indent=1)


def check_truth(path, by_candidate):
    """Compare with a CSV of known answers: candidate,example   (example 'none' = should not match)."""
    known = {}
    with open(path) as f:
        for row in csv.reader(f):
            if len(row) >= 2 and row[0].strip().lower() != 'candidate' and row[0][:1] != '#':
                known[row[0].strip().lower()] = row[1].strip().lower()
    right, wrong, clean, unclear = 0, [], 0, []
    for d in by_candidate:
        want = known.get(d.best.candidate.lower())
        if want is None:
            continue
        got = 'none' if d.status == 'NO MATCH' else d.best.example.lower()
        if want == 'none':
            if d.status in ('NO MATCH', 'REVIEW'):
                clean += 1
            else:
                unclear.append((d.best.candidate, want, '%s, %s' % (got, d.status)))
        elif got == want:
            right += 1
        else:
            wrong.append((d.best.candidate, want, '%s, %s' % (got, d.status)))
    total = right + len(wrong)
    print('\nCHECK AGAINST KNOWN ANSWERS')
    print('  right example ranked first: %d of %d' % (right, total))
    if clean or unclear:
        print('  unrelated circuits not accepted: %d of %d' % (clean, clean + len(unclear)))
    for name, want, got in wrong + unclear:
        print('    %-28s expected %-20s got %s' % (name, want, got))
    return right, total, clean, clean + len(unclear)


def main(argv=None):
    a = argparse.ArgumentParser(description='Find which HSPICE subckts are the same circuit as your examples.',
                                epilog='Example: python3 subckt_match.py --examples ex/ --candidates cand/ '
                                       '--html report.html')
    a.add_argument('--examples', nargs='+', required=True, metavar='PATH', help='files or folders with example subckts')
    a.add_argument('--candidates', nargs='+', required=True, metavar='PATH', help='files or folders to search')
    a.add_argument('--lib', nargs='+', default=[], metavar='PATH', help='cells called by them, for flattening only')
    a.add_argument('--all-examples', action='store_true',
                   help='also use subckts that another example calls as examples of their own')
    a.add_argument('--top', type=int, default=5, help='candidates listed per example (default 5)')
    a.add_argument('--html', metavar='FILE', help='write a report you can open in a browser')
    a.add_argument('--csv', metavar='FILE', help='write every ranked pair as a table')
    a.add_argument('--json', metavar='FILE', help='write full details (net map, device map, differences)')
    a.add_argument('--truth', metavar='FILE', help='CSV of known answers (candidate,example) to measure accuracy')
    a.add_argument('--show', metavar='NAME', help='only print how this subckt was read, then stop')
    a.add_argument('--map', nargs='+', default=[], metavar='MODEL=KIND',
                   help='tell the tool what a model is: n p r c l d npn pnp, or block for a black box')
    a.add_argument('--power', nargs='+', default=[], metavar='REGEX', help='extra supply net names')
    a.add_argument('--ground', nargs='+', default=[], metavar='REGEX', help='extra ground net names')
    a.add_argument('--ignore-rc', action='store_true', help='compare transistors only (for extracted netlists)')
    a.add_argument('--keep-dummies', action='store_true', help='do not drop dummies, decaps, antenna diodes')
    a.add_argument('--no-swap', action='store_true', help='do not try the example with NMOS and PMOS exchanged')
    a.add_argument('--min-score', type=float, default=65.0, help='below this score: NO MATCH (default 65)')
    a.add_argument('--accept', type=float, default=85.0, help='from this score: LIKELY (default 85)')
    a.add_argument('--max-devices', type=int, default=4000, help='skip larger flattened subckts (default 4000)')
    a.add_argument('--jobs', type=int, default=0, help='parallel processes (default: up to 8)')
    o = a.parse_args(argv)

    cfg = Config()
    for item in o.map:
        name, _, kind = item.partition('=')
        if kind.lower() not in KIND_WORDS:
            a.error('--map %s: the kind must be one of %s' % (item, ' '.join(sorted(KIND_WORDS))))
        cfg.device_map[name.lower()] = kind.lower()
    cfg.power_names, cfg.ground_names = [x.lower() for x in o.power], [x.lower() for x in o.ground]
    cfg.ignore_rc, cfg.keep_dummies, cfg.polarity = o.ignore_rc, o.keep_dummies, not o.no_swap
    cfg.min_score, cfg.accept, cfg.max_devices = o.min_score, o.accept, o.max_devices

    start = time.time()
    examples, lib_e, skip_e = load(o.examples, o.lib, cfg, 'examples', not o.all_examples)
    candidates, lib_c, skip_c = load(o.candidates, o.lib, cfg, 'candidates')
    if o.show:
        found = [c for c in examples + candidates if c.name.lower() == o.show.lower()]
        for c in found:
            describe(c)
        return 0 if found else 'No subckt named %s' % o.show
    if not examples or not candidates:
        return 'Nothing to compare: %d examples, %d candidates' % (len(examples), len(candidates))
    print('Read %d examples and %d candidates (%d transistors after clean-up)' % (
        len(examples), len(candidates), sum(c.n_mos for c in examples + candidates)))
    for name, why in skip_e + skip_c:
        print('  skipped %s: %s' % (name, why))
    missing = list(lib_e.undefined) + [n for n in lib_c.undefined if n not in lib_e.undefined]
    if missing:
        print('  WARNING: %d called subckts have no definition: %s%s\n'
              '           They are compared as closed boxes. Add their files with --lib for a full comparison.' % (
                  len(missing), ', '.join(missing[:6]), ' ...' if len(missing) > 6 else ''))
    if not cfg.ignore_rc:
        wired = [c.name for c in examples + candidates
                 if 0 < 2 * c.n_mos < sum(e.kind in 'RC' for e in c.reduced(1)[0])]
        if wired:
            print('  WARNING: many more R and C than transistors in %s%s\n'
                  '           If these netlists are extracted from layout, add --ignore-rc.' % (
                      ', '.join(wired[:6]), ' ...' if len(wired) > 6 else ''))
    notes = OrderedDict(lib_e.warnings)
    notes.update(lib_c.warnings)
    for text in list(notes)[:15]:
        print('  note: %s' % text)
    if len(notes) > 15:
        print('  ... and %d more notes' % (len(notes) - 15))

    def progress(stage, n, total):
        if sys.stderr.isatty() and (n % 50 == 0 or n == total):
            sys.stderr.write('\r%s %d of %d pairs ' % ('comparing' if stage == 1 else 'refining', n, total))
            if n == total:
                sys.stderr.write('\r' + ' ' * 50 + '\r')

    jobs = o.jobs or min(8, os.cpu_count() or 1)
    table = match_all(examples, candidates, cfg, jobs, progress)
    by_candidate, by_example = decide(table, len(examples), len(candidates), cfg)
    seconds = time.time() - start
    print_report(examples, candidates, by_candidate, by_example, o.top)
    count = Counter(d.status for d in by_candidate)
    print('\nSUMMARY  ' + '   '.join('%s %d' % (k, count[k]) for k in STATUS_HELP) + '   (%.1f s)' % seconds)
    if o.csv:
        write_csv(o.csv, candidates, by_candidate, by_example)
    if o.json:
        write_json(o.json, by_candidate, by_example, o.top)
    if o.html:
        write_html(o.html, examples, candidates, by_candidate, by_example, o.top, cfg)
    if o.truth:
        check_truth(o.truth, by_candidate)
    for path in (o.html, o.csv, o.json):
        if path:
            print('wrote %s' % path)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except BrokenPipeError:                           # the output was piped into 'head' or similar
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
