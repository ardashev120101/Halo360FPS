#!/usr/bin/env python3
"""Drops range clamps a pixel shader can never need (2026-12-01).

The game's pixel shader generator (game/source/platform/graphics/nv2a_psh.c) writes
every colour-mixing stage the same way: each input through max(x, 0.0), each
result through clamp(x, -1.0, 1.0), whatever the input is. The compiler keeps
them all, since it does not know that a texture's colour, a vertex colour or a
colour constant is never outside 0 to 1. This pass follows the range each
value can have, line by line, and rewrites:

    max(E, 0.0)          ->  E                    when E cannot be negative
    clamp(E, a, b)       ->  E                    when E is always within a..b
    clamp(E, -1.0, 1.0)  ->  clamp(E, 0.0, 1.0)   when E cannot be negative
                                                  (the GPU clamps to 0..1 for
                                                  free as part of the
                                                  instruction before)

What it takes as given (and shaders/shader_build.py --check-variants feeds the
simulator the same way, corners included):
  - a texture's colour is 0 to 1 (the console gives the GPU only unsigned
    formats; signed ones are converted in the shader text, which this reads);
  - the two vertex colours and back colours are 0 to 1 (the vertex shaders
    clamp them: nv2a_vsh.c lines 708 and 747);
  - the colour constants (ps_c0, ps_c1, the final two, the fog colour) are
    0 to 1 (the console makes them from bytes: xenon_d3d.inl, color_to_vec4).
  - the alpha test's reference is a whole number, 0 to 255 (from a byte, the
    same place); with that, "floor(v) > reference" is rewritten as
    "discard if reference + 1 > v", which passes exactly the same pixels.
Anything it cannot read makes every value "unknown" from there on, which only
ever keeps a clamp.

Used by shaders/shader_build.py (shorten, mask bit 8). Alone:
    shaders/shader_ranges.py <f_xxx.glsl>...    prints what it would drop
"""
import re
import sys

BIG = 1e30
UNKNOWN = (-BIG, BIG)
UNIT = (0.0, 1.0)
SIZES = {"float": 1, "vec2": 2, "vec3": 3, "vec4": 4}
GIVEN = {
    "xD0": [UNIT] * 4, "xD1": [UNIT] * 4, "xB0": [UNIT] * 4, "xB1": [UNIT] * 4,
    "xT0": [UNKNOWN] * 4, "xT1": [UNKNOWN] * 4, "xT2": [UNKNOWN] * 4, "xT3": [UNKNOWN] * 4, "xFog": [UNKNOWN],
    "ps_c0": [UNIT] * 4, "ps_c1": [UNIT] * 4, "ps_final_c0": [UNIT] * 4, "ps_final_c1": [UNIT] * 4,
    "fog_color": [UNIT] * 4, "fog_parameters": [UNKNOWN] * 4, "alpha_reference": [UNKNOWN],
    "bump_matrix": [UNKNOWN] * 4, "bump_luminance": [UNKNOWN] * 4, "texture_scale": [UNKNOWN] * 4,
}
TOKEN = re.compile(r"\s*(\d+\.\d*(?:[eE][-+]?\d+)?|\d+|\w+|==|!=|<=|>=|&&|\|\||[-+*/().,\[\]?:<>!])")
CHANNEL = {"r": 0, "g": 1, "b": 2, "a": 3, "x": 0, "y": 1, "z": 2, "w": 3}


class Unreadable(Exception):
    pass


def tokens_of(text):
    out, at = [], 0
    text = text.rstrip()
    while at < len(text):
        m = TOKEN.match(text, at)
        if not m:
            raise Unreadable(text[at:at + 20])
        out.append(m.group(1))
        at = m.end()
    return out


def clip(value):
    return (max(value[0], -BIG), min(value[1], BIG))


def spread(a, b):
    """two values with one or the same number of parts -> pairs of parts"""
    if len(a) == len(b):
        return list(zip(a, b))
    if len(a) == 1:
        return [(a[0], part) for part in b]
    if len(b) == 1:
        return [(part, b[0]) for part in a]
    raise Unreadable("sizes %d and %d" % (len(a), len(b)))


def times(p, q):
    products = [p[0] * q[0], p[0] * q[1], p[1] * q[0], p[1] * q[1]]
    return clip((min(products), max(products)))


class Reader:
    """One expression: its range, a part at a time, and its text with the needless clamps gone."""

    def __init__(self, tokens, known, counts):
        self.tokens, self.at, self.known, self.counts = tokens, 0, known, counts

    def peek(self):
        return self.tokens[self.at] if self.at < len(self.tokens) else None

    def take(self, expected=None):
        token = self.peek()
        if token is None or (expected is not None and token != expected):
            raise Unreadable("wanted %r, found %r" % (expected, token))
        self.at += 1
        return token

    def expression(self):
        value, text = self.product()
        while self.peek() in ("+", "-"):
            sign = self.take()
            other, other_text = self.product()
            if sign == "+":
                value = [clip((p[0] + q[0], p[1] + q[1])) for p, q in spread(value, other)]
            else:
                value = [clip((p[0] - q[1], p[1] - q[0])) for p, q in spread(value, other)]
            text = "%s %s %s" % (text, sign, other_text)
        return value, text

    def product(self):
        value, text = self.signed()
        while self.peek() in ("*", "/"):
            sign = self.take()
            other, other_text = self.signed()
            if sign == "*":
                value = [times(p, q) for p, q in spread(value, other)]
            else:
                value = [UNKNOWN for _ in spread(value, other)]
            text = "%s %s %s" % (text, sign, other_text)
        return value, text

    def signed(self):
        if self.peek() == "-":
            self.take()
            value, text = self.signed()
            return [(-p[1], -p[0]) for p in value], "-" + text
        return self.selected()

    def selected(self):
        value, text = self.single()
        while self.peek() == ".":
            self.take()
            name = self.take()
            if not all(c in CHANNEL for c in name) or any(CHANNEL[c] >= len(value) for c in name):
                raise Unreadable("." + name)
            value = [value[CHANNEL[c]] for c in name]
            text += "." + name
        return value, text

    def arguments(self):
        out = []
        if self.peek() != ")":
            out.append(self.expression())
            while self.peek() == ",":
                self.take()
                out.append(self.expression())
        self.take(")")
        return out

    def fixed(self, value):
        """the one number a value always is, or None"""
        return value[0][0] if all(p == value[0] and p[0] == p[1] for p in value) else None

    def single(self):
        token = self.take()
        if token == "(":
            value, text = self.expression()
            self.take(")")
            return value, "(" + text + ")"
        if re.match(r"\d", token):
            return [(float(token), float(token))], token
        if not re.match(r"[A-Za-z_]\w*$", token):
            raise Unreadable(token)
        if self.peek() == "(":
            self.take()
            if token in ("texture", "textureLod"):
                # (a texture's colour: 0 to 1; its coordinates are kept as written)
                depth, start = 1, self.at
                while depth:
                    inner = self.take()
                    depth += inner == "("
                    depth -= inner == ")"
                return [UNIT] * 4, token + "(" + join(self.tokens[start:self.at - 1]) + ")"
            arguments = self.arguments()
            texts = ", ".join(text for _, text in arguments)
            values = [value for value, _ in arguments]
            if token in SIZES:
                parts = [part for value in values for part in value]
                if len(parts) == 1:
                    parts = parts * SIZES[token]
                if len(parts) != SIZES[token]:
                    raise Unreadable("%s of %d parts" % (token, len(parts)))
                return parts, "%s(%s)" % (token, texts)
            if token in ("max", "min") and len(values) == 2:
                pairs = spread(values[0], values[1])
                pick = max if token == "max" else min
                result = [(pick(p[0], q[0]), pick(p[1], q[1])) for p, q in pairs]
                limit = self.fixed(values[1])
                if limit is not None and len(values[0]) >= len(values[1]) and all(
                        (p[0] >= limit) if token == "max" else (p[1] <= limit) for p in values[0]):
                    self.counts[token] = self.counts.get(token, 0) + 1
                    return values[0], "(" + arguments[0][1] + ")"
                return result, "%s(%s)" % (token, texts)
            if token == "clamp" and len(values) == 3:
                low, high = self.fixed(values[1]), self.fixed(values[2])
                if low is None or high is None:
                    return [UNKNOWN] * len(values[0]), "clamp(%s)" % texts
                if all(p[0] >= low and p[1] <= high for p in values[0]):
                    self.counts["clamp"] = self.counts.get("clamp", 0) + 1
                    return values[0], "(" + arguments[0][1] + ")"
                result = [(min(max(p[0], low), high), min(max(p[1], low), high)) for p in values[0]]
                if (low, high) == (-1.0, 1.0) and all(p[0] >= 0.0 for p in values[0]):
                    self.counts["clamp to 0..1"] = self.counts.get("clamp to 0..1", 0) + 1
                    return result, "clamp(%s, 0.0, 1.0)" % arguments[0][1]
                return result, "clamp(%s)" % texts
            if token == "dot" and len(values) == 2 and len(values[0]) == len(values[1]):
                low = high = 0.0
                for p, q in zip(values[0], values[1]):
                    product = times(p, q)
                    low, high = low + product[0], high + product[1]
                return [clip((low, high))], "dot(%s)" % texts
            if token == "abs" and len(values) == 1:
                return [(0.0 if p[0] <= 0.0 <= p[1] else min(abs(p[0]), abs(p[1])), max(abs(p[0]), abs(p[1])))
                        for p in values[0]], "abs(%s)" % texts
            if token in ("signed_byte", "signed_bytes") and len(values) == 1:
                return [(-128.0 / 127.0, 1.0)] * len(values[0]), "%s(%s)" % (token, texts)
            raise Unreadable(token + "()")
        if token not in self.known:
            raise Unreadable(token)
        value = self.known[token]
        if self.peek() == "[":
            self.take()
            index = self.take()
            self.take("]")
            return value, "%s[%s]" % (token, index)
        return value, token


def join(tokens):
    out = ""
    for token in tokens:
        if out and (re.match(r"\w", token[0]) and re.match(r"\w", out[-1]) or token in "?:" or out[-1] in "?:,"
                    or token in ("==", "!=", "<=", ">=", "&&", "||", "<", ">", "*", "/", "+", "-")
                    or out[-1] in "<>=*/+-&|" and out[-2:-1] != "("):
            out += " "
        out += token
    return out


def pieces(text):
    """a declaration's parts, split at the commas outside brackets"""
    out, depth, start = [], 0, 0
    for at, c in enumerate(text):
        depth += c in "(["
        depth -= c in ")]"
        if c == "," and depth == 0:
            out.append(text[start:at])
            start = at + 1
    out.append(text[start:])
    return out


def tighten(text):
    """(the shader's text with the needless clamps gone, what was dropped, lines not read)"""
    lines = text.split("\n")
    try:
        start = lines.index("void main()")
    except ValueError:
        return text, {}, 0
    known = {name: list(value) for name, value in GIVEN.items()}
    declared = set()
    counts, unread = {}, 0
    for number in range(start + 1, len(lines)):
        line = lines[number]
        body = line.strip()
        if not body or body in "{}" or body.startswith("/*") or body.startswith("//"):
            continue
        m = re.match(r"if \(!\(floor\((.*) \* 255\.0 \+ 0\.5\) > alpha_reference\)\) discard;$", body)
        if m:
            # The alpha test: floor(v) > reference. The reference is a whole number (the console
            # makes it from a byte: xenon_d3d.inl, constants[20]), so that is v >= reference + 1,
            # with the same v and no rounding anywhere new: the same pixels pass. Written as
            # "discard if reference + 1 > v" (v is never not-a-number: it is made from a value
            # that is 0 to 1), which the compiler turns into one comparing discard.
            try:
                reader = Reader(tokens_of(m.group(1)), known, counts)
                _, inner = reader.expression()
                if reader.peek() is None:
                    counts["alpha test"] = counts.get("alpha test", 0) + 1
                    lines[number] = "%sif (alpha_reference + 1.0 > %s * 255.0 + 0.5) discard;" % (
                        line[:len(line) - len(line.lstrip())], inner)
            except Unreadable:
                pass
            continue
        if re.match(r"if \(.*\) discard;$", body):
            continue
        indent = line[:len(line) - len(line.lstrip())]
        try:
            if not body.endswith(";"):
                raise Unreadable(body)
            m = re.match(r"(float|vec2|vec3|vec4) (.*);$", body)
            if m:
                rebuilt = []
                results = []
                for piece in pieces(m.group(2)):
                    n = re.match(r"\s*(\w+) = (.*)$", piece)
                    if not n:
                        raise Unreadable(piece)
                    reader = Reader(tokens_of(n.group(2)), known, counts)
                    before = dict(counts)
                    value, new = reader.expression()
                    if reader.peek() is not None:
                        counts.clear()
                        counts.update(before)
                        raise Unreadable(reader.peek())
                    if len(value) == 1:
                        value = value * SIZES[m.group(1)]
                    if len(value) != SIZES[m.group(1)]:
                        raise Unreadable(piece)
                    results.append((n.group(1), value))
                    rebuilt.append("%s = %s" % (n.group(1), new if counts != before else n.group(2).strip()))
                for name, value in results:
                    known[name] = value
                    declared.add(name)
                lines[number] = "%s%s %s;" % (indent, m.group(1), ", ".join(rebuilt))
                continue
            m = re.match(r"(\w+)(?:\.(\w+))? = (.*);$", body)
            if not m:
                raise Unreadable(body)
            name, channels, right = m.groups()
            reader = Reader(tokens_of(right), known, counts)
            before = dict(counts)
            value, new = reader.expression()
            if reader.peek() is not None:
                counts.clear()
                counts.update(before)
                raise Unreadable(reader.peek())
            if name in declared:
                current = known[name]
                if channels is None:
                    if len(value) == 1:
                        value = value * len(current)
                    if len(value) != len(current):
                        raise Unreadable(body)
                    known[name] = value
                else:
                    if len(value) == 1:
                        value = value * len(channels)
                    if len(value) != len(channels) or any(c not in CHANNEL or CHANNEL[c] >= len(current) for c in channels):
                        raise Unreadable(body)
                    current = list(current)
                    for c, part in zip(channels, value):
                        current[CHANNEL[c]] = part
                    known[name] = current
            elif name in known:
                raise Unreadable(body)   # (an input written to: not something the generator does)
            if counts != before:
                lines[number] = "%s%s%s = %s;" % (indent, name, "." + channels if channels else "", new)
        except Unreadable:
            unread += 1
            for name in declared:
                known[name] = [UNKNOWN] * len(known[name])
    return "\n".join(lines), counts, unread


def main():
    total = {}
    for name in sys.argv[1:]:
        text = open(name).read()
        new, counts, unread = tighten(text)
        for key, count in counts.items():
            total[key] = total.get(key, 0) + count
        print("%s: %s; %d lines not read" % (name.split("/")[-1], ", ".join("%d %s" % (count, key) for key, count in
                                                                             sorted(counts.items())) or "nothing", unread))
    print("in all:", total)


if __name__ == "__main__":
    main()
