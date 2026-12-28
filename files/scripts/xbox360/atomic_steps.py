#!/usr/bin/env python3
"""atomic_steps.py PROGRAM.elf ROOM [--foreign FROM-TO] [--leave NAME] [--list]: puts every atomic step of a finished program for the Xbox 360 by the rule that keeps clear of a fault in its processor.

An atomic step on the PowerPC is a look with a reservation (lwarx) and a store that is only made while the reservation holds (stwcx.). In every Xbox 360 a step can get lost, says who made its hypervisor
(https://news.ycombinator.com/item?id=42467878 and https://news.ycombinator.com/item?id=42470772), unless on each hardware thread every look is followed by a store at the same address before there is a look
at another one, with interrupts away in between, since the system may turn to another thread there. Microsoft's compiler keeps to that. Clang and GCC do not know of it: wherever a comparison between the two says
that nothing is to be stored, the look stays without a store. What gets lost then may be the step that says "this lock is free again" or "my part is done", and whoever waits for it waits for good.
Shown on a console on 2026-12-28 with the game's own program, six threads that count in words which they share: 423 of 6,906 million steps were lost as the compilers had written them, none of 9,708 million
after this script.

It works on the finished file, so all of them are done at once: the game's, the C library's, and those of what lies between the game and the system. Each look becomes a jump into ROOM, a stretch of the
program's code that was left empty for it (steps_room.c). There stands a copy of all that can run from the look to its store, between instructions that switch interrupts off and back as they were (mfmsr,
mtmsrd REGISTER,1), and a jump back. Where a way leads out without a store, what was found is stored back first.
What the copy needs are one to four registers that hold nothing. Where they cannot be shown to be free they are put on the stack in the meantime.

  --foreign A-B    addresses of code whose compiler may keep something in a register over a call because it knows that the called function leaves it alone (GCC): there nothing counts as
                   free, and the stack is used. "all": everywhere
  --leave NAME     a function whose steps stay as they are: a test's own, which breaks the rule on purpose
  --harmless       the same without the instructions that only the console's own processor takes: such a program runs under Linux, to show that the copies do what the originals did
  --apart FILE     what is code in this file, too, has been through here already: it stays as it is
  --only A-B       only these, by their number: to look for one whose copy does something else
  --list           says what became of each

It stops, and leaves the file as it is, where it finds a way into the middle of such a stretch, or anything else that it does not know. "look at it": it could not see for itself that the store is at the address of
the look."""
import argparse
import collections
import struct
import sys
from pathlib import Path

LWARX, LDARX, STWCX, STDCX = 20, 84, 150, 214
MOST = 14           # instructions from a look to its store
STEPS = 4000        # that are followed to see whether a register is free


class Stop(Exception):
    pass


def bits(w, first, last):
    """as the processor's book counts them: 0 is the highest"""
    return (w >> (31 - last)) & ((1 << (last - first + 1)) - 1)


def signed(value, width):
    return value - (1 << width) if value >> (width - 1) else value


def op_of(w):
    return w >> 26


def x_of(w):
    return bits(w, 21, 30)


def is_look(w):
    return op_of(w) == 31 and x_of(w) in (LWARX, LDARX)


def is_store(w):
    return op_of(w) == 31 and x_of(w) in (STWCX, STDCX) and w & 1


D, A, B = (lambda w: bits(w, 6, 10)), (lambda w: bits(w, 11, 15)), (lambda w: bits(w, 16, 20))

# instructions with the number 31 in front, by their second one: r reads, w writes; d a b are the three registers (a0: register 0 there means none)
SECOND = {}
for row, numbers in {
        "r:a b": (0, 32, 4, 68), "r:a0 b": (6, 38, 7, 39, 71, 103, 359, 135, 167, 199, 231, 487, 519, 775, 551, 807, 647, 903, 679, 935, 535, 599, 663, 727, 983, 54, 86, 246, 278, 982, 1014, 470),
        "w:d r:a0 b": (LWARX, LDARX, 21, 23, 87, 279, 341, 343, 532, 534, 790), "w:d a r:a b": (53, 55, 119, 311, 373, 375), "r:d a0 b": (STWCX, STDCX, 149, 151, 215, 407, 660, 662, 918),
        "w:a r:d a b": (181, 183, 247, 439), "w:a r:a b": (567, 631, 695, 759), "w:a r:d b": (24, 27, 28, 60, 124, 284, 316, 412, 444, 476, 536, 539, 792, 794), "w:a r:d": (26, 58, 824, 826, 827, 922, 954, 986),
        "w:d": (19, 83, 339, 371), "r:d": (144, 146, 178, 467), "": (598, 854)}.items():
    for n in numbers:
        SECOND[n] = row
# (those with nine bits: the tenth says whether they look for an overflow)
for row, numbers in {"w:d r:a b": (8, 9, 10, 11, 40, 73, 75, 136, 138, 233, 235, 266, 457, 459, 489, 491), "w:d r:a": (104, 200, 202, 232, 234)}.items():
    for n in numbers:
        SECOND[n] = SECOND[n | 512] = row


def registers(w):
    """(those that are read, those that are written) of the general ones; None: not known here"""
    o, d, a, b = op_of(w), D(w), A(w), B(w)
    a0 = {a} - {0}
    if o in (7, 8, 12, 13):
        return {a}, {d}
    if o in (10, 11, 3):
        return {a}, set()
    if o in (14, 15):
        return a0, {d}
    if o == 20:
        return {d, a}, {a}
    if o == 21 or 24 <= o <= 29:
        return {d}, {a}
    if o == 23:
        return {d, b}, {a}
    if o == 30:
        return {d, a, b}, {a}
    if o in (32, 34, 40, 42):
        return a0, {d}
    if o in (33, 35, 41, 43):
        return {a}, {d, a}
    if o in (36, 38, 44):
        return a0 | {d}, set()
    if o in (37, 39, 45):
        return {a, d}, {a}
    if o == 46:
        return a0, set(range(d, 32)) - {a}
    if o == 47:
        return a0 | set(range(d, 32)), set()
    if o in (48, 50, 52, 54):
        return a0, set()
    if o in (49, 51, 53, 55):
        return {a}, {a}
    if o == 58:
        return (a0, {d}) if w & 3 != 1 else ({a}, {d, a})
    if o == 62:
        return (a0 | {d}, set()) if w & 3 != 1 else ({a, d}, {a})
    if o in (59, 63):
        return set(), set()
    if o in (4, 5, 6):      # (the vector unit; its loads and stores have their addresses in a and b)
        return {a, b}, set()
    if o == 19 and x_of(w) not in (16, 528):
        return set(), set()
    if o == 31 and x_of(w) in SECOND:
        reads, writes, into = set(), set(), None
        for word in SECOND[x_of(w)].replace(":", " ").split():
            if word in "rw":
                into = reads if word == "r" else writes
            else:
                into.update({"d": {d}, "a": {a}, "b": {b}, "a0": a0}[word])
        return reads, writes
    return None


class Program:
    def __init__(self, path):
        self.data = bytearray(Path(path).read_bytes())
        if self.data[:6] != b"\x7fELF\x01\x02":
            raise Stop("%s is no program of 32 bits with the highest byte first" % path)
        self.sections, self.symbols, self.notes = [], {}, []
        at, size, count = struct.unpack_from(">I", self.data, 0x20)[0], *struct.unpack_from(">HH", self.data, 0x2E)
        heads = [struct.unpack_from(">10I", self.data, at + i * size) for i in range(count)]
        self.names = collections.defaultdict(list)
        for _, kind, flags, address, offset, length, link, _, _, each in heads:
            if kind == 1 and flags & 4:
                self.sections.append((address, length, offset))
            if kind == 2:
                text = heads[link][4]
                for k in range(0, length, each):
                    name, value, bytes_, info, _, _ = struct.unpack_from(">IIIBBH", self.data, offset + k)
                    end = self.data.index(b"\0", text + name)
                    name = self.data[text + name:end].decode("ascii", "replace")
                    if name:
                        self.symbols[name] = (value, bytes_)
                        self.names[value].append(name)
        self.code = {}
        for address, length, offset in self.sections:
            for k in range(0, length & ~3, 4):
                self.code[address + k] = struct.unpack_from(">I", self.data, offset + k)[0]

    def write(self, address, word):
        for start, length, offset in self.sections:
            if start <= address < start + length:
                struct.pack_into(">I", self.data, offset + address - start, word)
                self.code[address] = word
                return
        raise Stop("%08x is in no code" % address)


def target(address, w):
    if op_of(w) == 18:
        return (0 if w & 2 else address) + signed(w & 0x03FFFFFC, 26) & 0xFFFFFFFF
    return (0 if w & 2 else address) + signed(w & 0xFFFC, 16) & 0xFFFFFFFF


def leads_to_store(code, address, left=MOST):
    """whether a store with a reservation can come from here, before any other look and in the same function"""
    while left > 0:
        w = code.get(address)
        if w is None or is_look(w):
            return False
        if is_store(w):
            return True
        o = op_of(w)
        if o == 18:
            if w & 1:
                return False
            address, left = target(address, w), left - 1
            continue
        if o == 16:
            return leads_to_store(code, target(address, w), left - 1) or leads_to_store(code, address + 4, left - 1)
        if o == 17 or o == 19 and x_of(w) in (16, 528):
            return False
        address, left = address + 4, left - 1
    return False


SAVES = ("_savegpr", "_restgpr", "_savefpr", "_restfpr", "_savevr", "_restvr")


def free_registers(program, address, candidates):
    """those of the candidates that nothing reads from here on before it has written them"""
    code, live = program.code, set()
    todo, seen, steps = [(address, frozenset(candidates))], set(), 0
    while todo:
        at, asked = todo.pop()
        while True:
            asked = asked - live
            if not asked or (at, asked) in seen:
                break
            seen.add((at, asked))
            steps += 1
            w = code.get(at)
            if w is None or steps > STEPS:
                live |= asked
                break
            o = op_of(w)
            if o == 18:
                to = target(at, w)
                if any(name.startswith(SAVES) for name in program.names.get(to, ())):
                    live |= asked
                    break
                if w & 1:           # a call: eight registers may be handed over, and three are anybody's
                    live |= asked & set(range(3, 11))
                    asked -= {0, 11, 12}
                    at += 4
                else:
                    at = to
                continue
            if o == 16:
                if w & 1:
                    live |= asked
                    break
                todo.append((target(at, w), asked))
                at += 4
                continue
            if o == 19 and x_of(w) in (16, 528):
                if x_of(w) == 528 and not w & 1:        # (a table of ways, or the end by way of another function: nobody knows where to)
                    live |= asked
                    break
                live |= asked & set(range(3, 11))
                always = bits(w, 6, 10) & 20 == 20
                if w & 1:
                    asked -= {0, 11, 12}
                elif always:
                    break
                at += 4
                continue
            if o == 17:
                live |= asked
                break
            if w == 0 or o == 31 and x_of(w) == 4 and bits(w, 6, 10) == 31:      # (a trap: nothing comes behind it)
                break
            known = registers(w)
            if known is None:
                live |= asked
                break
            reads, writes = known
            live |= asked & reads
            asked -= writes
            at += 4
    return set(candidates) - live


def value_of(program, at, register, steps=48):
    """what a register holds in front of the instruction AT, as (where that was made, so much more), as far as the row of instructions above says it"""
    more = 0
    while steps > 0:
        at, steps = at - 4, steps - 1
        w = program.code.get(at)
        if w is None or op_of(w) in (16, 17, 18) or op_of(w) == 19 and x_of(w) in (16, 528):
            break               # (another way may lead here, or a function has been in between)
        known = registers(w)
        if known is None:
            return "unknown at %08x" % at, 0
        if register not in known[1]:
            continue
        if op_of(w) == 14 and A(w):                                             # addi
            register, more = A(w), more + signed(w & 0xFFFF, 16)
        elif op_of(w) == 31 and x_of(w) == 444 and D(w) == B(w):                # mr
            register = D(w)
        else:
            return "made at %08x" % at, more
    return "register %d above %08x" % (register, at), more


def address_of(program, at, a, b):
    """an address of two registers, the first of which may be none"""
    parts = [value_of(program, at, r) for r in ((a, b) if a else (b,))]
    return sorted(where for where, _ in parts), sum(more for _, more in parts)


class Room:
    """what is written into the room, with places in it that are only known later"""

    def __init__(self, start, size):
        self.start, self.size, self.words, self.asks = start, size, [], []

    def here(self):
        return self.start + 4 * len(self.words)

    def put(self, word):
        self.words.append(word)
        if 4 * len(self.words) > self.size:
            raise Stop("the room is too small: %d bytes" % self.size)

    def jump(self, to):
        off = to - self.here()
        if not -0x2000000 <= off < 0x2000000:
            raise Stop("%08x is too far from the room" % to)
        self.put(0x48000000 | off & 0x03FFFFFC)

    def ask(self, word, label):
        """a branch of the short kind to a place in the room"""
        self.asks.append((len(self.words), word, label))
        self.put(0)

    def fill(self, labels):
        for at, word, label in self.asks:
            off = labels[label] - (self.start + 4 * at)
            if not -0x8000 <= off < 0x8000:
                raise Stop("a stretch is longer than a short branch")
            self.words[at] = word & ~0xFFFC | off & 0xFFFC
        self.asks = []


def sets_first_field(w):
    """what an instruction does to the first field of the condition register: None nothing, else the instruction that does the same again without any other effect"""
    o = op_of(w)
    if o in (10, 11) or o == 31 and x_of(w) in (0, 32):
        return w if bits(w, 6, 8) == 0 else None
    if o == 13:
        return 0x2C000000 | D(w) << 16                  # (cmpwi REGISTER,0: the same as a dot behind an instruction)
    if o in (28, 29) or o in (20, 21, 23) and w & 1 or o == 30 and w & 1:
        return 0x2C000000 | A(w) << 16
    if o == 31 and w & 1 and registers(w) is not None and x_of(w) not in (STWCX, STDCX):
        _, writes = registers(w)
        if len(writes) == 1:
            return 0x2C000000 | next(iter(writes)) << 16
    if o == 31 and x_of(w) in (144,) or o == 19 and x_of(w) in (0, 33, 129, 193, 225, 257, 289, 417, 449):
        # (mtcrf, mcrf and the logic of single bits: only what does not touch the first field is let through)
        first = bits(w, 12, 12) if o == 31 else bits(w, 6, 8) == 0
        if first:
            raise Stop("%08x changes the first condition field in a way that is not known here" % w)
    return None


class NotKnown(Stop):
    """a way out where nobody can say what the first condition field holds: it has to be kept in a register"""


def copy(program, address, room, harmless, foreign):
    """the stretch that begins with the look at ADDRESS. -> (the kind of it, the addresses that are in it)"""
    before = len(room.words)
    try:
        return copied(program, address, room, harmless, foreign, False)
    except NotKnown:
        del room.words[before:]
        room.asks = []
        return copied(program, address, room, harmless, foreign, True)


def copied(program, address, room, harmless, foreign, keeps_field):
    code, look = program.code, program.code[address]
    d, a, b = D(look), A(look), B(look)
    stretch, todo, leads_out = [], [address + 4], False
    # all that can run from the look to a store
    while todo:
        at = todo.pop()
        while at not in stretch and leads_to_store(code, at):
            w = code[at]
            stretch.append(at)
            if is_store(w):
                break
            if op_of(w) == 18:
                at = target(at, w)
            elif op_of(w) == 16:
                if bits(w, 6, 10) & 4 != 4 or w & 3:
                    raise Stop("%08x: a branch that counts, inside a stretch" % at)
                todo.append(target(at, w))
                leads_out |= not leads_to_store(code, target(at, w)) or not leads_to_store(code, at + 4)
                at += 4
            else:
                if registers(w) is None:
                    raise Stop("%08x: %08x is not known" % (at, w))
                at += 4
    if not any(is_store(code[at]) for at in stretch):
        raise Stop("%08x: a look without a store" % address)
    used, written = {d, a, b}, set()
    for at in stretch:
        if op_of(code[at]) not in (16, 18):
            reads, writes = registers(code[at])
            used |= reads | writes
            written |= writes
        if is_store(code[at]):
            sa, sb = A(code[at]), B(code[at])
            if x_of(code[at]) - x_of(look) not in (STWCX - LWARX, STDCX - LDARX):
                raise Stop("%08x: a look and a store of two sizes" % address)
            # (where the store's registers are written in between, the compiler has put the same address together anew)
            if (sa, sb) != (a, b) and (sb, sa) != (a, b) and not {a, b, sa, sb} & (written | {d}) - {0} and address_of(program, address, sa, sb) != address_of(program, address, a, b):
                program.notes.append("%08x: whether the store at %08x is at the same address could not be seen: look at it" % (address, at))
    # what the copy needs: the machine's state; the address, where the look or what follows it writes over it; what was found, where a way leads out and it has been written over
    keeps_address = d in (a, b) or leads_out and bool({a, b} & written)
    keeps_found = leads_out and d in written
    need = 1 + keeps_address + keeps_found + keeps_field
    free = set() if foreign else free_registers(program, address, [r for r in (0, 11, 12, 5, 6, 7, 8, 9, 10) if r not in used])
    choice = (12, 11, 0, 10, 9, 8, 7, 6, 5, 4, 3)
    order = [r for r in choice if r in free]
    on_stack = []
    if len(order) < need:
        if 1 in used:
            raise Stop("%08x: a stretch that uses the stack, and too few registers are free" % address)
        on_stack = [r for r in choice if r not in used and r not in order][:need - len(order)]
        if len(order) + len(on_stack) < need:
            raise Stop("%08x: no register is left" % address)
        order += on_stack
    was, *more = order[:need]
    base = more.pop(0) if keeps_address else None
    found = more.pop(0) if keeps_found else d
    field = more.pop(0) if keeps_field else None
    nop = 0x60000000
    if on_stack:
        room.put(0x9421FFE0)                                    # stwu r1,-32(r1)
        for i, r in enumerate(on_stack):
            room.put(0x90010000 | r << 21 | (4 * i + 4))        # stw
    if keeps_address:
        room.put(0x7C000214 | base << 21 | a << 16 | b << 11 if a else 0x7C000378 | b << 21 | base << 16 | b << 11)       # add, or mr
    room.put(0x38000000 | was << 21 if harmless else 0x7C0000A6 | was << 21)        # mfmsr
    room.put(0x38000000 | d << 21)                              # li d,0  (what it held is written over by the look in any case)
    room.put(nop if harmless else 0x7C010164 | d << 21)         # mtmsrd d,1
    room.put(look & 0xFFE007FF | base << 11 if keeps_address else look)
    if keeps_found:
        room.put(0x7C000378 | d << 21 | found << 16 | d << 11)  # mr

    def leave(to):
        room.put(nop if harmless else 0x7C010164 | was << 21)
        if on_stack:
            for i, r in enumerate(on_stack):
                room.put(0x80010000 | r << 21 | (4 * i + 4))    # lwz
            room.put(0x38210020)                                # addi r1,r1,32
        room.jump(to)

    def stored_back(again):
        """what was found goes back to where it was found, if the reservation still holds. The first condition field is as it was then"""
        if again is None and not keeps_field:
            raise NotKnown("%08x: a way out whose first condition field is not known" % address)
        where = base << 11 if keeps_address else a << 16 | b << 11
        if again is None:
            room.put(0x7C180026 | field << 21)                  # mfocrf field,0x80
        room.put(0x7C000001 | found << 21 | where | (STWCX if x_of(look) == LWARX else STDCX) << 1)
        room.put(0x7C180120 | field << 21 if again is None else again)          # mtocrf 0x80,field

    labels, ends, waiting = {}, {}, [(address + 4, None)]
    while waiting or ends:
        if waiting:
            at, again = waiting.pop()
            while at not in labels:
                labels[at] = room.here()
                w = code[at]
                if is_store(w):
                    room.put(w)
                    leave(at + 4)
                    break
                if op_of(w) == 18:
                    at = target(at, w)
                    continue
                if op_of(w) == 16:
                    to, on = target(at, w), at + 4
                    if to in stretch and on in stretch:
                        room.ask(w, to)
                        waiting.append((to, again))
                        at = on
                    elif on in stretch:
                        room.ask(w, "out %08x %s" % (to, again))
                        ends["out %08x %s" % (to, again)] = to, again
                        at = on
                    elif to in stretch:
                        room.ask(w, to)
                        waiting.append((to, again))
                        stored_back(again)
                        leave(on)
                        break
                    else:
                        raise Stop("%08x: a branch that leads to no store" % at)
                    continue
                does = sets_first_field(w)
                if does is not None:
                    again = does
                elif again is not None and registers(w)[1] & registers(again)[0]:
                    over = registers(w)[1] & registers(again)[0]
                    if over != {d} or not keeps_found or op_of(again) in (10, 11) and A(again) != d:
                        again = None        # (what was compared is written over)
                    else:                   # (what was found is still there, in another register)
                        again = again & ~(31 << 16) | found << 16 if A(again) == d else again
                        again = again & ~(31 << 11) | found << 11 if op_of(again) == 31 and B(again) == d else again
                room.put(w)
                at += 4
            else:
                if room.words and labels[at] != room.here():
                    room.ask(0x42800000, at)        # (bc 20,0: always. Somewhere else in the copy it goes on in the same way)
        else:
            name, (to, again) = ends.popitem()
            labels[name] = room.here()
            stored_back(again)
            leave(to)
    room.fill(labels)
    return "%d on the stack" % len(on_stack) if on_stack else "free", stretch


def main():
    say = argparse.ArgumentParser(usage=__doc__.replace("%", "%%"))
    say.add_argument("program")
    say.add_argument("room")
    say.add_argument("--harmless", action="store_true")
    say.add_argument("--foreign", action="append", default=[])
    say.add_argument("--leave", action="append", default=[])
    say.add_argument("--apart")
    say.add_argument("--only", help="FROM-TO: only these of the looks, by their number, for a search")
    say.add_argument("--list", action="store_true")
    told = say.parse_args()
    program = Program(told.program)
    if told.room not in program.symbols:
        raise Stop("no %s in %s" % (told.room, told.program))
    start, size = program.symbols[told.room]
    room = Room(start, size)
    foreign = [(0, 1 << 32) if f == "all" else tuple(int(x, 16) for x in f.split("-")) for f in told.foreign]
    code = program.code
    if any(code.get(start + k) != 0 for k in range(0, size, 4)):
        raise Stop("the room %s is not empty: this file has been here already" % told.room)
    for name in told.leave:
        if name not in program.symbols or not program.symbols[name][1]:
            raise Stop("no function %s in %s" % (name, told.program))
    left = [program.symbols[name] for name in told.leave]
    apart = Program(told.apart).code if told.apart else {}
    mine = [at for at in code if at not in apart and not any(a <= at < a + size_ for a, size_ in left)]
    looks = sorted(at for at in mine if is_look(code[at]))
    stores = {at for at in mine if is_store(code[at])}
    if told.only:
        low, high = map(int, told.only.split("-"))
        looks, stores = looks[low:high], set()
    began, inside, kinds = {}, set(), collections.Counter()
    for address in looks:
        began[address] = room.here()
        kind, stretch = copy(program, address, room, told.harmless, any(a <= address < b for a, b in foreign))
        kinds[kind] += 1
        inside |= set(stretch)
        if told.list:
            print("%08x %s, %d instructions: %s" % (address, kind, len(stretch), (program.names.get(address) or [""])[0]))
    # nobody else may come into the middle of a stretch
    lonely = stores - inside
    if lonely:
        raise Stop("stores without a look: %s" % ", ".join("%08x" % at for at in sorted(lonely)[:8]))
    heads = set(looks)
    for at, w in code.items():
        if op_of(w) in (16, 18) and at not in inside:
            to = target(at, w)
            if to in inside and to not in heads:
                raise Stop("%08x leads into the middle of a stretch, %08x" % (at, to))
    for at in inside:
        before = code.get(at - 4)
        if at - 4 not in inside and at - 4 not in heads and before is not None:
            o = op_of(before)
            ends = o == 18 and not before & 1 or o == 19 and x_of(before) in (16, 528) and bits(before, 6, 10) & 20 == 20 and not before & 1 or before == 0
            # (behind a store the original goes on at what follows it, which may be the look of the next round, never the middle of one)
            if not ends:
                raise Stop("%08x comes into a stretch from above, at %08x" % (at - 4, at))
    for i, w in enumerate(room.words):
        program.write(start + 4 * i, w)
    for address, to in began.items():
        off = to - address
        if not -0x2000000 <= off < 0x2000000:
            raise Stop("%08x is too far from the room" % address)
        program.write(address, 0x48000000 | off & 0x03FFFFFC)
    Path(told.program).write_bytes(program.data)
    for note in program.notes:
        print("locks: " + note)
    print("locks: %d atomic steps by the rule%s: %s; %d of %d bytes of the room" % (len(looks), " (harmless)" if told.harmless else "", ", ".join("%d %s" % (n, k) for k, n in kinds.most_common()),
                                                                                          4 * len(room.words), size))


if __name__ == "__main__":
    try:
        main()
    except Stop as why:
        sys.exit("atomic_steps.py: %s" % why)
