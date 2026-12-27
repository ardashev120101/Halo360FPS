#!/usr/bin/env python3
"""Writes a pixel shader anew in as few steps as it needs (2026-12-21).

The GPU's 48 arithmetic units give the whole screen about one instruction slot a clock: a slot of a shader drawn over the
whole picture is 0.036 ms. The text OpenCE's generator writes (game/source/platform/graphics/nv2a_psh.c)
follows the Xbox's mixing stages one by one: every input mapped, every result clamped, a colour of one number carried as
three. shader_ranges.py drops the clamps that can never act; what is left is still about twice what the colour needs: the
moving lights' two shaders took 35 and 60 slots for 18 and 32.

This pass reads main() into single numbers: what each part of the result is made of, down to the textures, the values handed
on and the constants. Then, with the range every number can have (as shader_ranges.py takes them as given):

  - sums are kept as constant + factor x number + ..., products as factor x the numbers multiplied, so 2 x (8 x (2b - 1)) is
    one step, and 1 x, + 0, x 0 are none;
  - clamps of clamps are one clamp, and one that cannot act is none; "between 0 and 1" is free on this GPU;
  - what leads nowhere is gone, and what is needed twice is worked out once.

It is written back as vectors: red, green and blue that are made the same way become one step on three numbers; what is the
same number in all three is worked out once as one number, and the single numbers of a product are multiplied together first
(the GPU's second, single-number unit does those beside the vectors).

The result is the same but for the last bits of the arithmetic. shaders/shader_simple_pack.py puts the texts written
anew into the console's shader file, each only where its program is shorter and gives, in the simulator, the same colours
and discards as the program the file holds for that entry (shaders/shader_simplify_check.py, same()); a text it
cannot read stays as it was.

What the compiler (xost) does with a text matters as much as what the text says (forms2.txt):
  - a number added to a vector is added one channel at a time, three steps for one, unless it is written as a channel
    repeated (s.zzz) or a vector of its own: splat();
  - a ?: whose sides are not plain names becomes a branch, and a lone one with 0.0 or 1.0 for its last side is compiled
    wrong: both sides are named, so it is a select;
  - a power is a chain of products: x^32 is written by squaring (power()).

    shaders/shader_simplify.py <f_xxx.glsl>...       prints the text written anew
"""
import math
import re
import sys

BIG = 1e30
TOKEN = re.compile(r"\s*(\d+\.\d*(?:[eE][-+]?\d+)?|\d+|\w+|==|!=|<=|>=|&&|\|\||[-+*/().,\[\]?:<>!])")
CHANNEL = {"r": 0, "g": 1, "b": 2, "a": 3, "x": 0, "y": 1, "z": 2, "w": 3}
SIZES = {"float": 1, "vec2": 2, "vec3": 3, "vec4": 4}
UNIT = (0.0, 1.0)
ANY = (-BIG, BIG)
# (what each name's numbers can be: shader_ranges.py says why)
GIVEN = {"xD0": UNIT, "xD1": UNIT, "xB0": UNIT, "xB1": UNIT, "ps_c0": UNIT, "ps_c1": UNIT, "ps_final_c0": UNIT,
         "ps_final_c1": UNIT, "fog_color": UNIT, "alpha_reference": (0.0, 255.0)}


class Unreadable(Exception):
    pass


class Graph:
    """Numbers and what they are made of; the same thing is made once. A node: (kind, what)"""

    def __init__(self):
        self.nodes, self.known, self.range, self.shape, self.shapes = [], {}, [], [], {}

    def add(self, kind, what, bounds, shape):
        key = (kind, what)
        if key in self.known:
            return self.known[key]
        self.known[key] = at = len(self.nodes)
        self.nodes.append(key)
        self.range.append((max(bounds[0], -BIG), min(bounds[1], BIG)))
        # (its shape: the same for two numbers that differ only in which channel they are from)
        self.shape.append(self.shapes.setdefault(shape, len(self.shapes)))
        return at

    # ---- leaves
    def constant(self, value):
        value = float(value)
        if value == 0.0:
            value = 0.0   # (no minus zero)
        return self.add("k", value, (value, value), ("k",))

    def value(self, node):
        return self.nodes[node][1] if self.nodes[node][0] == "k" else None

    def given(self, name, index, channel):
        base = name.split("[")[0]
        return self.add("in", (name, channel), GIVEN.get(base, ANY), ("in", name))

    def texel(self, unit, coordinates, channel):
        return self.add("tex", (unit, coordinates, channel), UNIT, ("tex", unit, coordinates))

    # ---- sums: constant + factor x node + ...
    def parts(self, node):
        kind, what = self.nodes[node]
        if kind == "k":
            return what, {}
        if kind == "sum":
            return what[0], dict(what[1])
        return 0.0, {node: 1.0}

    def sum(self, constant, terms):
        terms = {n: f for n, f in terms.items() if f != 0.0}
        if not terms:
            return self.constant(constant)
        if constant == 0.0 and len(terms) == 1:
            (node, factor), = terms.items()
            if factor == 1.0:
                return node
        order = tuple(sorted(terms.items(), key=lambda t: (self.shape[t[0]], t[0])))
        low = high = constant
        for node, factor in order:
            a, b = self.range[node]
            low += min(a * factor, b * factor)
            high += max(a * factor, b * factor)
        return self.add("sum", (constant, order), (low, high), ("sum", constant, tuple((self.shape[n], f) for n, f in order)))

    def plus(self, a, b, sign=1.0):
        ka, ta = self.parts(a)
        kb, tb = self.parts(b)
        for node, factor in tb.items():
            ta[node] = ta.get(node, 0.0) + sign * factor
        return self.sum(ka + sign * kb, ta)

    def scaled(self, node, factor):
        constant, terms = self.parts(node)
        return self.sum(constant * factor, {n: f * factor for n, f in terms.items()})

    # ---- products: factor x node x node ...
    def factors(self, node):
        """(factor, the nodes multiplied)"""
        kind, what = self.nodes[node]
        if kind == "k":
            return what, ()
        if kind == "mul":
            return 1.0, what
        if kind == "sum" and what[0] == 0.0 and len(what[1]) == 1:
            inner, factor = what[1][0]
            more, nodes = self.factors(inner)
            return factor * more, nodes
        return 1.0, (node,)

    def times(self, a, b):
        fa, na = self.factors(a)
        fb, nb = self.factors(b)
        factor, nodes = fa * fb, tuple(sorted(na + nb, key=lambda n: (self.shape[n], n)))
        if factor == 0.0:
            return self.constant(0.0)
        # (a sum times a plain factor: into the sum, so that the factor costs nothing)
        if len(nodes) == 1:
            return self.scaled(nodes[0], factor)
        if not nodes:
            return self.constant(factor)
        low, high = 1.0, 1.0
        at = 0
        while at < len(nodes):
            x, y = self.range[nodes[at]]
            if at + 1 < len(nodes) and nodes[at + 1] == nodes[at]:   # (a square)
                x, y = (0.0 if x <= 0.0 <= y else min(x * x, y * y)), max(x * x, y * y)
                at += 1
            ends = (low * x, low * y, high * x, high * y)
            low, high = min(ends), max(ends)
            at += 1
        product = self.add("mul", nodes, (low, high), ("mul", tuple(self.shape[n] for n in nodes)))
        return product if factor == 1.0 else self.sum(0.0, {product: factor})

    def dot(self, a, b):
        """of two lists of numbers"""
        pairs = [(x, y) for x, y in zip(a, b) if self.value(x) != 0.0 and self.value(y) != 0.0]
        # (one number with one number, n times: n x y)
        if pairs and len({x for x, _ in pairs}) == 1 and len({y for _, y in pairs}) == 1:
            return self.scaled(self.times(pairs[0][0], pairs[0][1]), float(len(pairs)))
        if len(pairs) < 3 or all(self.value(x) is not None or self.value(y) is not None for x, y in pairs):
            total = self.constant(0.0)
            for x, y in pairs:
                total = self.plus(total, self.times(x, y))
            return total
        # (the first side is the one whose three numbers have the smaller shape, so that a.b is b.a)
        if [self.shape[x] for x, _ in pairs] > [self.shape[y] for _, y in pairs]:
            pairs = [(y, x) for x, y in pairs]
        low = high = 0.0
        for x, y in pairs:
            (a0, a1), (b0, b1) = self.range[x], self.range[y]
            ends = (a0 * b0, a0 * b1, a1 * b0, a1 * b1)
            low, high = low + min(ends), high + max(ends)
        if all(x == y for x, y in pairs):
            low = max(low, 0.0)
        return self.add("dot", tuple(pairs), (low, high), ("dot", tuple((self.shape[x], self.shape[y]) for x, y in pairs)))

    # ---- limits
    def limit(self, node, low, high):
        """between low and high (either None: no such limit)"""
        kind, what = self.nodes[node]
        low = -BIG if low is None else low
        high = BIG if high is None else high
        if kind == "k":
            return self.constant(min(max(what, low), high))
        if kind == "limit":   # (one within the other)
            node, inner_low, inner_high = what
            low, high = min(max(inner_low, low), high), min(max(inner_high, low), high)
        a, b = self.range[node]
        if a >= high:
            return self.constant(high)
        if b <= low:
            return self.constant(low)
        if low == high:
            return self.constant(low)
        if a >= low:
            low = -BIG
        if b <= high:
            high = BIG
        if low == -BIG and high == BIG:
            return node
        # (a value that is never below 0: "not over 1" as "between 0 and 1", which is free)
        if low == -BIG and high == 1.0 and a >= 0.0:
            low = 0.0
        if high == BIG and low == 0.0 and b <= 1.0:
            high = 1.0
        return self.add("limit", (node, low, high), (max(a, low), min(b, high)), ("limit", self.shape[node], low, high))

    def larger(self, a, b):
        if self.value(b) is not None:
            return self.limit(a, self.value(b), None)
        if self.value(a) is not None:
            return self.limit(b, self.value(a), None)
        (a0, a1), (b0, b1) = self.range[a], self.range[b]
        if a0 >= b1:
            return a
        if b0 >= a1:
            return b
        return self.add("max", tuple(sorted((a, b))), (max(a0, b0), max(a1, b1)), ("max", tuple(sorted((self.shape[a], self.shape[b])))))

    def smaller(self, a, b):
        if self.value(b) is not None:
            return self.limit(a, None, self.value(b))
        if self.value(a) is not None:
            return self.limit(b, None, self.value(a))
        return self.scaled(self.larger(self.scaled(a, -1.0), self.scaled(b, -1.0)), -1.0)

    def over(self, a, b):
        if self.value(b) is not None and self.value(b) != 0.0:
            return self.scaled(a, 1.0 / self.value(b))
        low, high = self.range[b]
        bounds = (1.0 / high, 1.0 / low) if low > 0.0 else ANY
        return self.times(a, self.add("rcp", b, bounds, ("rcp", self.shape[b])))

    def odd(self, node):
        """1 where int(n x 255 + 0.5) is odd, else 0: the Xbox's mixing stages' choice by the lowest bit of r0's alpha"""
        if self.value(node) is not None:
            return self.constant(float(int(self.value(node) * 255.0 + 0.5) & 1))
        return self.add("odd", node, (0.0, 1.0), ("odd", self.shape[node]))

    def choose(self, how, left, right, yes, no):
        if yes == no:
            return yes
        a, b = self.value(left), self.value(right)
        if a is not None and b is not None:
            return yes if {"!=": a != b, "==": a == b, ">": a > b, "<": a < b, ">=": a >= b, "<=": a <= b}[how] else no
        low, high = min(self.range[yes][0], self.range[no][0]), max(self.range[yes][1], self.range[no][1])
        return self.add("choose", (how, left, right, yes, no), (low, high),
                        ("choose", how, self.shape[left], self.shape[right], self.shape[yes], self.shape[no]))


class Reader:
    """main() of the generator's text, statement by statement, into the graph"""

    def __init__(self, text):
        self.graph = Graph()
        self.names = {}
        self.samplers = dict(re.findall(r"uniform sampler(2D|3D|Cube) (tex\d);", text) and
                             [(n, k) for k, n in re.findall(r"uniform sampler(2D|3D|Cube) (tex\d);", text)])
        for kind, name, count in re.findall(r"uniform (\w+) (\w+)(\[\d+\])?;", text):
            if kind in SIZES:
                self.names[name] = ("array" if count else "given", SIZES[kind])
        for kind, name in re.findall(r"^(?:layout\([^)]*\) )?in (\w+) (\w+);", text, re.M):
            self.names[name] = ("given", SIZES[kind])
        self.values = {}
        self.discards, self.depth, self.color = [], None, None
        body = text[text.index("void main()"):]
        body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
        body = body[body.index("{") + 1:body.rindex("}")]
        self.block(body)
        if self.color is None:
            raise Unreadable("no colour")

    def block(self, body):
        at = 0
        while at < len(body):
            rest = body[at:].lstrip()
            at = len(body) - len(rest)
            if not rest:
                break
            if rest[0] == "{":
                depth, end = 0, 0
                for end, c in enumerate(rest):
                    depth += (c == "{") - (c == "}")
                    if not depth:
                        break
                outside = dict(self.values)
                self.block(rest[1:end])
                # (names made inside are gone; those of outside keep what they were given)
                self.values = {n: v for n, v in self.values.items() if n in outside}
                at += end + 1
                continue
            end = rest.index(";")
            self.statement(rest[:end].strip())
            at += end + 1

    def statement(self, text):
        g = self.graph
        m = re.match(r"if \((.*)\) discard$", text, re.S)
        if m:
            how, left, right = self.condition(m.group(1))
            self.discards.append((how, left, right))
            return
        m = re.match(r"(float|vec[234]) (.*)$", text, re.S)
        if m:
            size = SIZES[m.group(1)]
            for one in self.split(m.group(2)):
                name, _, expression = one.partition("=")
                value = self.whole(expression)
                if len(value) != size:
                    if len(value) != 1:
                        raise Unreadable(text)
                    value = value * size
                self.values[name.strip()] = value
            return
        m = re.match(r"(\w+)(?:\.(\w+))? = (.*)$", text, re.S)
        if not m:
            raise Unreadable(text)
        name, channels, value = m.group(1), m.group(2), self.whole(m.group(3))
        if name == "fragment_color":
            if channels or len(value) != 4:
                raise Unreadable(text)
            self.color = value
        elif name == "gl_FragDepth":
            self.depth = value
        elif name in self.values:
            to = list(self.values[name])
            places = [CHANNEL[c] for c in channels] if channels else list(range(len(to)))
            if len(value) == 1 and len(places) > 1:
                value = value * len(places)
            if len(value) != len(places):
                raise Unreadable(text)
            for place, number in zip(places, value):
                to[place] = number
            self.values[name] = to
        else:
            raise Unreadable(text)

    @staticmethod
    def split(text):
        """at the commas outside brackets"""
        out, depth, start = [], 0, 0
        for at, c in enumerate(text):
            depth += (c == "(") - (c == ")")
            if c == "," and not depth:
                out.append(text[start:at])
                start = at + 1
        return out + [text[start:]]

    # ---- expressions
    ODD = re.compile(r"\(int\(([\w.]+) \* 255\.0 \+ 0\.5\) & 1\) != 0")

    def whole(self, text):
        self.tokens, self.at = [], 0
        text = self.ODD.sub(r"odd(\1) != 0.0", text.strip())
        at = 0
        while at < len(text):
            m = TOKEN.match(text, at)
            if not m:
                raise Unreadable(text[at:at + 30])
            self.tokens.append(m.group(1))
            at = m.end()
            while at < len(text) and text[at].isspace():
                at += 1
        value = self.ternary()
        if self.at != len(self.tokens):
            raise Unreadable(text)
        return value

    def condition(self, text):
        m = re.match(r"(.*?)\s*(==|!=|<=|>=|<|>)\s*(.*)$", text, re.S)
        if not m or "&&" in text or "||" in text or "?" in text:
            raise Unreadable(text)
        left, right = self.whole(m.group(1)), self.whole(m.group(3))
        if len(left) != 1 or len(right) != 1:
            raise Unreadable(text)
        return m.group(2), left[0], right[0]

    def peek(self):
        return self.tokens[self.at] if self.at < len(self.tokens) else None

    def take(self, what=None):
        token = self.peek()
        if token is None or (what and token != what):
            raise Unreadable("%s for %s in %s" % (token, what, " ".join(self.tokens)[:80]))
        self.at += 1
        return token

    @staticmethod
    def pairs(a, b):
        if len(a) == len(b):
            return list(zip(a, b))
        if len(a) == 1:
            return [(a[0], y) for y in b]
        if len(b) == 1:
            return [(x, b[0]) for x in a]
        raise Unreadable("sizes %d and %d" % (len(a), len(b)))

    def ternary(self):
        left = self.additive()
        if self.peek() in ("!=", "==", ">", "<", ">=", "<="):
            how = self.take()
            right = self.additive()
            self.take("?")
            yes = self.ternary()
            self.take(":")
            no = self.ternary()
            if len(left) != 1 or len(right) != 1:
                raise Unreadable("a condition of vectors")
            return [self.graph.choose(how, left[0], right[0], y, n) for y, n in self.pairs(yes, no)]
        return left

    def additive(self):
        value = self.product()
        while self.peek() in ("+", "-"):
            sign = 1.0 if self.take() == "+" else -1.0
            value = [self.graph.plus(a, b, sign) for a, b in self.pairs(value, self.product())]
        return value

    def product(self):
        value = self.unary()
        while self.peek() in ("*", "/"):
            how = self.take()
            other = self.unary()
            value = [(self.graph.times if how == "*" else self.graph.over)(a, b) for a, b in self.pairs(value, other)]
        return value

    def unary(self):
        if self.peek() == "-":
            self.take()
            return [self.graph.scaled(a, -1.0) for a in self.unary()]
        value = self.primary()
        while self.peek() == ".":
            self.take()
            channels = self.take()
            try:
                value = [value[CHANNEL[c]] for c in channels]
            except (KeyError, IndexError):
                raise Unreadable("." + channels)
        return value

    def arguments(self):
        self.take("(")
        out = []
        while self.peek() != ")":
            out.append(self.ternary())
            if self.peek() == ",":
                self.take()
        self.take(")")
        return out

    def primary(self):
        g, token = self.graph, self.take()
        if token == "(":
            value = self.ternary()
            self.take(")")
            return value
        if re.match(r"\d", token):
            return [g.constant(float(token))]
        if token in SIZES:
            size, value = SIZES[token], [x for a in self.arguments() for x in a]
            if len(value) == 1:
                value = value * size
            if len(value) < size:
                raise Unreadable(token)
            return value[:size]
        if token == "odd":
            (a,) = self.arguments()
            if len(a) != 1:
                raise Unreadable("odd of a vector")
            return [g.odd(a[0])]
        if token in ("max", "min"):
            a, b = self.arguments()
            return [(g.larger if token == "max" else g.smaller)(x, y) for x, y in self.pairs(a, b)]
        if token == "clamp":
            a, low, high = self.arguments()
            if len(low) != 1 or len(high) != 1 or g.value(low[0]) is None or g.value(high[0]) is None:
                raise Unreadable("clamp")
            return [g.limit(x, g.value(low[0]), g.value(high[0])) for x in a]
        if token == "dot":
            a, b = self.arguments()
            return [g.dot(a, b)]
        if token == "mix":
            a, b, t = self.arguments()
            return [g.plus(x, g.times(k, g.plus(y, x, -1.0))) for (x, y), (_, k) in zip(self.pairs(a, b), self.pairs(a if len(a) > 1 else b, t))]
        if token == "texture":
            self.take("(")
            unit = self.take()
            self.take(",")
            where = self.ternary()
            self.take(")")
            if unit not in self.samplers or len(where) != (2 if self.samplers[unit] == "2D" else 3):
                raise Unreadable("texture " + unit)
            return [g.texel(unit, tuple(where), c) for c in range(4)]
        if token in self.values:
            return list(self.values[token])
        if token in self.names:
            kind, size = self.names[token]
            name = token
            if kind == "array":
                self.take("[")
                name = "%s[%d]" % (token, int(self.take()))
                self.take("]")
            return [g.given(name, 0, c) for c in range(size)]
        raise Unreadable(token)


def number(value):
    text = repr(round(value, 9)) if abs(value) >= 1e-3 else repr(float("%.9g" % value))
    return text if "." in text or "e" in text else text + ".0"


class Writer:
    """the graph back into text: vectors where red, green and blue are made alike"""

    def __init__(self, reader):
        self.reader, self.g = reader, reader.graph
        self.lines, self.made, self.count, self.fetched = [], {}, 0, {}
        self.uses = {}

    # ---- how often each group of numbers is needed: what is needed once is written where it is needed
    def visit(self, group):
        group = self.as_one(group)
        self.uses[group] = self.uses.get(group, 0) + 1
        if self.uses[group] > 1:
            return
        for part in self.needs(group):
            self.visit(part)

    @staticmethod
    def as_one(group):
        return (group[0],) if len(set(group)) == 1 else tuple(group)

    def alike(self, group):
        """the same kind of step in every part, with as many parts each"""
        kinds = {self.g.nodes[n][0] for n in group}
        if len(kinds) != 1:
            return None
        kind = kinds.pop()
        whats = [self.g.nodes[n][1] for n in group]
        if kind == "sum":
            return kind if len({len(w[1]) for w in whats}) == 1 and all(len({self.g.shape[w[1][i][0]] for w in whats}) == 1
                                                                       for i in range(len(whats[0][1]))) else None
        if kind == "mul":
            return kind if len({len(w) for w in whats}) == 1 else None
        if kind == "limit":
            return kind if len({w[1:] for w in whats}) == 1 else None
        if kind == "dot":
            return None
        if kind == "in":
            return kind if len({w[0] for w in whats}) == 1 else None
        if kind == "tex":
            return kind if len({w[:2] for w in whats}) == 1 else None
        if kind == "choose":
            return kind if len({w[:3] for w in whats}) == 1 else None
        return kind

    def needs(self, group):
        """the groups a group is made of"""
        g = self.g
        if len(group) > 1 and not self.alike(group):
            return [(n,) for n in dict.fromkeys(group)]
        whats = [g.nodes[n][1] for n in group]
        kind = g.nodes[group[0]][0]
        if kind == "sum":
            return [tuple(w[1][i][0] for w in whats) for i in range(len(whats[0][1]))]
        if kind == "mul":
            return [tuple(w[i] for w in whats) for i in range(len(whats[0]))]
        if kind == "limit":
            return [tuple(w[0] for w in whats)]
        if kind == "dot":
            return [tuple(x for x, _ in whats[0]), tuple(y for _, y in whats[0])]
        if kind == "tex":
            return [whats[0][1]] if (whats[0][0], whats[0][1]) not in self.fetched and not self.fetched.update({(whats[0][0], whats[0][1]): None}) else []
        if kind == "rcp":
            return [tuple(whats)]
        if kind == "max":
            return [tuple(w[0] for w in whats), tuple(w[1] for w in whats)]
        if kind == "choose":
            return [(whats[0][1],), (whats[0][2],), tuple(w[3] for w in whats), tuple(w[4] for w in whats)]
        if kind == "odd":
            return [(whats[0],)]
        return []

    # ---- the text of a group; a group of one number is a float, wherever three are asked for
    def expression(self, group):
        group = self.as_one(group)
        if group in self.made:
            return self.made[group]
        text, simple = self.written(group)
        if self.uses.get(group, 0) > 1 and not simple:
            name = "%s%d" % ("f" if len(group) == 1 else "v", self.count)
            self.count += 1
            self.lines.append("\t%s %s = %s;" % ("float" if len(group) == 1 else "vec%d" % len(group), name, text))
            text = name
        self.made[group] = text
        return text

    @staticmethod
    def channels(places):
        return "".join("xyzw"[p] for p in places)

    def written(self, group):
        """(text, whether it is a name already)"""
        g, size = self.g, len(group)
        kinds = {g.nodes[n][0] for n in group}
        if kinds == {"k"}:
            values = [number(g.value(n)) for n in group]
            return (values[0] if size == 1 else "vec%d(%s)" % (size, ", ".join(values))), True
        kind = g.nodes[group[0]][0] if size == 1 else self.alike(group)
        if not kind:
            return "vec%d(%s)" % (size, ", ".join(self.expression((n,)) for n in group)), False
        whats = [g.nodes[n][1] for n in group]
        if kind == "in":
            name, channels = whats[0][0], [w[1] for w in whats]
            whole = self.reader.names[name.split("[")[0]][1]
            if whole == 1:
                return name, True
            return (name if channels == list(range(whole)) else name + "." + self.channels(channels)), True
        if kind == "tex":
            unit, where = whats[0][:2]
            name = self.fetched.get((unit, where))
            if not name:
                name = "s" + unit[3:] + ("_%d" % self.count if any(v and v.startswith("s" + unit[3:]) for v in self.fetched.values()) else "")
                self.count += 1
                self.fetched[(unit, where)] = name
                text = self.vector(where)
                self.lines.append("\tvec4 %s = texture(%s, %s);" % (name, unit, text))
            return name + "." + self.channels([w[2] for w in whats]), True
        if kind == "mul":
            singles, vectors = [], []
            parts = [self.as_one(tuple(w[i] for w in whats)) for i in range(len(whats[0]))]
            for part in dict.fromkeys(parts):
                times = parts.count(part)
                text = self.expression(part) if times == 1 else self.power(part, times)
                (singles if len(part) == 1 else vectors).append(text)
            text = " * ".join(vectors)
            if singles and vectors:
                text += " * " + ("(%s)" % " * ".join(singles) if len(singles) > 1 else singles[0])
            elif singles:
                text = " * ".join(singles)
            return "(%s)" % text, False
        if kind == "sum":
            constants = [w[0] for w in whats]
            out = []
            for i in range(len(whats[0][1])):
                part = tuple(w[1][i][0] for w in whats)
                factors = [w[1][i][1] for w in whats]
                text = self.expression(part) if size == 1 or len(set(part)) > 1 else self.splat(part[0], size)
                if len(set(factors)) > 1:
                    text += " * vec%d(%s)" % (size, ", ".join(number(f) for f in factors))
                elif factors[0] == -1.0:
                    text = "-" + text
                elif factors[0] != 1.0:
                    text += " * " + number(factors[0])
                out.append(text)
            if any(constants):
                out.append(number(constants[0]) if len(set(constants)) == 1 else
                           "vec%d(%s)" % (size, ", ".join(number(c) for c in constants)))
            # (a group of three whose sum has only single numbers in it cannot be: it would be one number)
            text = " + ".join(out).replace("+ -", "- ")
            return "(%s)" % text, False
        if kind == "limit":
            low, high = whats[0][1:]
            text = self.expression(tuple(w[0] for w in whats))
            if low == -BIG:
                return "min(%s, %s)" % (text, number(high)), False
            if high == BIG:
                return "max(%s, %s)" % (text, number(low)), False
            return "clamp(%s, %s, %s)" % (text, number(low), number(high)), False
        if kind == "dot":
            pairs = whats[0]
            return "dot(%s, %s)" % (self.vector(tuple(x for x, _ in pairs)), self.vector(tuple(y for _, y in pairs))), False
        if kind == "rcp":
            return "(1.0 / %s)" % self.expression(tuple(whats)), False
        if kind == "max":
            return "max(%s, %s)" % (self.expression(tuple(w[0] for w in whats)), self.expression(tuple(w[1] for w in whats))), False
        if kind == "choose":
            # (both sides named: then glslang writes a select, not a branch. With a branch the compiler takes the last side
            # for both when a shader has one ?: alone whose last side is 0.0 or 1.0)
            how, left, right = whats[0][:3]
            if g.nodes[left][0] == "odd" and g.value(right) == 0.0 and how in ("!=", "=="):
                # (as the generator writes it: the compiler takes this form)
                test = "(int(%s * 255.0 + 0.5) & 1) %s 0" % (self.expression((g.nodes[left][1],)), how)
            else:
                test = "%s %s %s" % (self.expression((left,)), how, self.expression((right,)))
            return "(%s ? %s : %s)" % (test, self.named(tuple(w[3] for w in whats)), self.named(tuple(w[4] for w in whats))), False
        if kind == "odd":
            raise Unreadable("the lowest bit's choice used as a number")
        raise Unreadable(kind)

    def named(self, group):
        """a group as a name of its own or a number, never an expression"""
        text = self.vector(group)
        if re.match(r"^-?\d", text) or re.match(r"^[A-Za-z_]\w*$", text) or re.match(r"^vec\d\([-\d., e]*\)$", text):
            return text
        name = "%s%d" % ("f" if len(group) == 1 else "v", self.count)
        self.count += 1
        self.lines.append("\t%s %s = %s;" % ("float" if len(group) == 1 else "vec%d" % len(group), name, text))
        return name

    def power(self, group, times):
        """a group to a whole power, by squaring: x^32 in five steps"""
        key = ("power", group, times)
        if key in self.made:
            return self.made[key]
        if times == 1:
            return self.expression(group)
        half = self.power(group, times // 2)
        text = "(%s * %s)" % (half, half) if times % 2 == 0 else "(%s * %s * %s)" % (half, half, self.expression(group))
        if times >= 4 or self.uses.get(group, 0) > 1:
            name = "%s%d" % ("f" if len(group) == 1 else "v", self.count)
            self.count += 1
            self.lines.append("\t%s %s = %s;" % ("float" if len(group) == 1 else "vec%d" % len(group), name, text))
            text = name
        self.made[key] = text
        return text

    def splat(self, node, size):
        """one number as a vector of size: a channel of a vector repeated, or a vector of its own. (The compiler adds a
        number to a vector one channel at a time, three steps for one, but a vector of one number in a single step)"""
        key = ("splat", node, size)
        if key in self.made:
            return self.made[key]
        text = self.expression((node,))
        m = re.match(r"^([A-Za-z_]\w*(?:\[\d+\])?)\.([xyzw])$", text)
        if m:
            text = "%s.%s" % (m.group(1), m.group(2) * size)
        elif re.match(r"^[A-Za-z_]\w*$", text) and self.reader.names.get(text, ("", 0))[1] == 1:
            text = "vec%d(%s)" % (size, text)
            name = "v%d" % self.count
            self.count += 1
            self.lines.append("\tvec%d %s = %s;" % (size, name, text))
            text = name
        else:
            name = "v%d" % self.count
            self.count += 1
            self.lines.append("\tvec%d %s = vec%d(%s);" % (size, name, size, text))
            text = name
        self.made[key] = text
        return text

    def vector(self, group):
        """a group as a vector of its size, one number or not"""
        text = self.expression(group)
        return "vec%d(%s)" % (len(group), text) if len(group) > 1 and len(set(group)) == 1 else text

    def body(self):
        r, g = self.reader, self.g
        color, alpha = tuple(r.color[:3]), (r.color[3],)
        tests = []
        for how, left, right in r.discards:
            # (the numbers known before the draw on one side: "reference + 1 > 255 a + 0.5" is one step and the test)
            k, terms = g.parts(g.plus(left, right, -1.0))
            fixed = {n: f for n, f in terms.items() if g.nodes[n][0] == "in" and g.nodes[n][1][0].split("[")[0] in
                     ("alpha_reference", "ps_c0", "ps_c1", "ps_final_c0", "ps_final_c1", "fog_color")}
            moving = {n: f for n, f in terms.items() if n not in fixed}
            if len(moving) == 1 and how in (">", "<", ">=", "<="):
                (node, factor), = moving.items()
                turned = {">": "<", "<": ">", ">=": "<=", "<=": ">="}[how] if factor > 0 else how
                bound = g.sum(-k / abs(factor) if factor > 0 else k / abs(factor),
                              {n: (-f if factor > 0 else f) / abs(factor) for n, f in fixed.items()})
                # (bound compared with the moving number: k + f n + factor m > 0)
                tests.append((turned, bound, node))
            else:
                tests.append((how, left, right))
        for how, left, right in tests:
            self.visit((left,))
            self.visit((right,))
        self.visit(color)
        self.visit(alpha)
        if r.depth is not None:
            self.visit(tuple(r.depth))
        self.fetched = {}
        for how, left, right in tests:
            self.lines.append("\tif (%s %s %s) discard;" % (self.expression((left,)), how, self.expression((right,))))
        rgb, a = self.vector(color), self.expression(alpha)
        if r.depth is not None:
            self.lines.append("\tgl_FragDepth = %s;" % self.expression(tuple(r.depth)))
        self.lines.append("\tfragment_color = vec4(%s, %s);" % (rgb, a))
        return "\n".join(self.lines)


def simplify(text):
    """the text with main() written anew; Unreadable when something in it is not known here"""
    body = Writer(Reader(text)).body()
    return text[:text.index("void main()")] + "void main()\n{\n" + body + "\n}\n"


if __name__ == "__main__":
    for path in sys.argv[1:]:
        source = open(path).read()
        try:
            print(simplify(source)[source.index("void main()"):])
        except Unreadable as problem:
            print("%s: not read: %s" % (path, problem))


# ---- mistakes put in on purpose, which shaders/shader_simplify_check.py must find
FAULTS = ("clamp", "minus", "dot", "power", "discard")


def plant(fault):
    """a mistake in this pass: clamp (an upper limit dropped where it acts), minus (a difference taken the wrong way round),
    dot (a dot product of three without its last pair), power (one factor too few in a power), discard (the alpha test's
    comparison turned)"""
    if fault == "clamp":
        limit = Graph.limit

        def wrong(self, node, low, high):
            return limit(self, node, low, None if high == 1.0 and low is not None and low < 0.0 else high)
        Graph.limit = wrong
    elif fault == "minus":
        plus = Graph.plus
        Graph.plus = lambda self, a, b, sign=1.0: plus(self, b, a, -1.0) if sign < 0.0 else plus(self, a, b, sign)
    elif fault == "dot":
        dot = Graph.dot
        Graph.dot = lambda self, a, b: dot(self, a[:2], b[:2]) if len(a) == 3 and len(b) == 3 else dot(self, a, b)
    elif fault == "power":
        power = Writer.power
        Writer.power = lambda self, group, times: power(self, group, times - 1 if times > 2 else times)
    elif fault == "discard":
        body = Writer.body

        def turned(self):
            lines = body(self).split("\n")
            for at, line in enumerate(lines):
                if line.lstrip().startswith("if (") and line.endswith(") discard;"):
                    lines[at] = line.replace(" > ", " <= ", 1) if " > " in line else line.replace(" < ", " >= ", 1)
                    break
            return "\n".join(lines)
        Writer.body = turned
    else:
        raise ValueError("no such fault: " + fault)
