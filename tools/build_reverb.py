#!/usr/bin/env python3
"""Write Reverb.txt (room reverb for stock maps) from Creative's EAX room files.

Only numbers go in: reverb settings per room, and which room each cell of a map is
in. The .eal files are not redistributable: keep them out of the repo. The result is
checked against the actors in each map. Format: docs/port-notes.md.

    python tools/build_reverb.py <folder with .eal files> <UT99 Maps folder>
"""
import glob
import multiprocessing
import os
import struct
import sys

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   "app/src/main/assets/ut99_patches/System/Reverb.txt")
CELL = 16  # smallest cell, Unreal units (a player is 78 tall)


def index(d, o):
    """Unreal compact index."""
    b = d[o]; o += 1
    neg, value = b & 128, b & 63
    if b & 64:
        shift = 6
        while True:
            b = d[o]; o += 1
            value |= (b & 127) << shift; shift += 7
            if not b & 128 or shift > 32:
                break
    return (-value if neg else value), o


def map_points(path):
    """Locations of the actors in a .unr file."""
    d = open(path, "rb").read()
    _, version, _, name_n, name_o, exp_n, exp_o, imp_n, imp_o = struct.unpack_from("<9I", d)
    names, o = [], name_o
    for _ in range(name_n):
        if version & 0xffff >= 64:
            n, o = index(d, o)
            names.append(d[o:o + n - 1].decode("latin1")); o += n + 4
        else:
            end = d.index(b"\0", o)
            names.append(d[o:end].decode("latin1")); o = end + 5
    imports, o = [], imp_o
    for _ in range(imp_n):
        _, o = index(d, o); _, o = index(d, o); o += 4
        n, o = index(d, o); imports.append(names[n])
    actors, o = [], exp_o
    for _ in range(exp_n):
        cls, o = index(d, o); _, o = index(d, o); o += 4
        _, o = index(d, o); flags = struct.unpack_from("<I", d, o)[0]; o += 4
        size, o = index(d, o)
        if size:
            offset, o = index(d, o)
            if flags & 0x02000000:  # has a state frame: an actor
                actors.append(offset)
    for o in actors:
        node, o = index(d, o); _, o = index(d, o); o += 12
        if node:
            _, o = index(d, o)
        while True:
            n, o = index(d, o)
            if names[n] == "None":
                break
            info = d[o]; o += 1
            kind, code = info & 15, info >> 4 & 7
            if kind == 10:
                _, o = index(d, o)
            if code < 5: size = (1, 2, 4, 12, 16)[code]
            elif code == 5: size = d[o]; o += 1
            elif code == 6: size = struct.unpack_from("<H", d, o)[0]; o += 2
            else: size = struct.unpack_from("<I", d, o)[0]; o += 4
            if kind == 3:  # bool: the value is in the info byte
                continue
            if info & 128:
                o += 2 if d[o] & 128 else 1
            if names[n] == "Location" and size == 12:
                yield struct.unpack_from("<3f", d, o)
            o += size


def read_eal(path):
    d = open(path, "rb").read()
    o = d.index(b"lisp", d.index(b"envp"))
    rooms = [struct.unpack_from("<2i3fififI3fI", d, o + 8 + 56 * i)
             for i in range(struct.unpack_from("<I", d, o + 4)[0] // 56)]
    o = d.index(b"gema"); g = d[o + 8:o + 8 + struct.unpack_from("<I", d, o + 4)[0]]
    extra_n, zone_n, _, node_n, leaf_n = struct.unpack_from("<5I", g)
    rooms_o = 20 + 16 * extra_n
    zone_rooms = struct.unpack_from("<%di" % zone_n, g, rooms_o)
    nodes_o = rooms_o + 4 + 4 * zone_n * (zone_n + 4)
    leaves_o = nodes_o + 44 * node_n; boxes_o = leaves_o + 8 * leaf_n
    if boxes_o + 4 > len(g) or boxes_o + 4 + 28 * struct.unpack_from("<I", g, boxes_o)[0] != len(g):
        return None
    leaf_zones = struct.unpack_from("<%di" % (2 * leaf_n), g, leaves_o)[1::2]

    # Rooms are in (X, Z, -Y) of the Unreal location.
    nodes = []
    for i in range(node_n):
        px, pz, py, nx, nz, ny, front, back = struct.unpack_from("<6f2I", g, nodes_o + 44 * i)
        py, ny = -py, -ny
        nodes.append((nx, ny, nz, px * nx + py * ny + pz * nz, front, back))

    def leaf_room(child):
        """Room number, -1 for no reverb, None for solid."""
        leaf = child & 0x7fffffff
        zone = leaf_zones[leaf] if leaf < leaf_n else -1
        if not 0 <= zone < zone_n:
            return None
        return zone_rooms[zone] if 0 <= zone_rooms[zone] < len(rooms) else -1
    return rooms, nodes, leaf_room


def room_at(nodes, leaf_room, p):
    child = 0
    while not child >> 31:
        nx, ny, nz, w, front, back = nodes[child]
        child = front if p[0] * nx + p[1] * ny + p[2] * nz >= w else back
    return leaf_room(child)


def rooms_in(nodes, leaf_room, x, y, z, half, start, found):
    """Adds the rooms that a cube touches. Returns the first node that divides it."""
    child, top = start, None
    while not child >> 31:
        nx, ny, nz, w, front, back = nodes[child]
        side = x * nx + y * ny + z * nz - w
        if abs(side) < half * (abs(nx) + abs(ny) + abs(nz)):
            top = child
            rooms_in(nodes, leaf_room, x, y, z, half, front, found)
            rooms_in(nodes, leaf_room, x, y, z, half, back, found)
            return top
        child = front if side >= 0 else back
    room = leaf_room(child)
    if room is not None:
        found[room] = found.get(room, 0) + 1
    return child


# A cell is one character: "+" and then its 8 parts, or a room, "-" for no reverb,
# "." for solid.
def encode(nodes, leaf_room, x, y, z, half, start):
    found = {}
    top = rooms_in(nodes, leaf_room, x, y, z, half, start, found)
    if len(found) > 1 and 2 * half > CELL:
        h = half / 2
        parts = [encode(nodes, leaf_room, x + (h if i & 1 else -h), y + (h if i & 2 else -h),
                        z + (h if i & 4 else -h), h, top) for i in range(8)]
        kinds = set(parts) - {"."}
        if len(kinds) > 1 or any(len(k) > 1 for k in kinds):
            return "+" + "".join(parts)
        return kinds.pop() if kinds else "."
    room = None
    if found:
        room = room_at(nodes, leaf_room, (x, y, z))
        if room is None:
            room = max(found, key=found.get)
    return "." if room is None else "-" if room < 0 else chr(97 + room)


def decode(text, x, y, z, half, p):
    """What the game does, to check the result."""
    pos = 0
    while text[pos] == "+":
        half /= 2
        part = (p[0] >= x) | (p[1] >= y) << 1 | (p[2] >= z) << 2
        x += half if p[0] >= x else -half
        y += half if p[1] >= y else -half
        z += half if p[2] >= z else -half
        pos += 1
        for _ in range(part):
            left = 1
            while left:
                left += 7 if text[pos] == "+" else -1
                pos += 1
    return None if text[pos] == "." else -1 if text[pos] == "-" else ord(text[pos]) - 97


def gain(millibels):
    return 0 if millibels <= -10000 else 10 ** (millibels / 2000)


def room_line(r):
    """EAX 2.0 listener settings as AL_EFFECT_EAXREVERB values, in ALReverbRoom order."""
    room, room_hf, _, decay, decay_hf, refl, refl_delay, late, late_delay, _, size, diffusion, air, flags = r
    values = (gain(room), gain(room_hf), decay, decay_hf, gain(refl), refl_delay, gain(late), late_delay,
              min(size ** 3 / 16, 1), diffusion, gain(air))
    return "room " + " ".join("%.3g" % v for v in values) + " %d" % bool(flags & 32)


def convert(job):
    """One map: its lines for Reverb.txt, actors in the right room, actors."""
    eal, unr = job
    data = read_eal(eal)
    if not data:
        return None
    rooms, nodes, leaf_room = data
    actors = [p for p in map_points(unr) if room_at(nodes, leaf_room, p) is not None]
    low = [min(p[i] for p in actors) for i in range(3)]
    high = [max(p[i] for p in actors) for i in range(3)]
    size = CELL
    while size < max(h - l for l, h in zip(low, high)) + 512:
        size *= 2
    x, y, z = (round((l + h) / 2) for l, h in zip(low, high))
    cells = encode(nodes, leaf_room, x, y, z, size / 2, 0)
    good = sum(decode(cells, x, y, z, size / 2, p) == room_at(nodes, leaf_room, p) for p in actors)
    lines = ["map " + os.path.basename(unr)[:-4]] + [room_line(r) for r in rooms]
    return lines + ["cells %d %d %d %d" % (x, y, z, size), cells], good, len(actors)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    maps = {os.path.basename(p)[:-4].lower(): p for p in glob.glob(os.path.join(sys.argv[2], "*.unr"))}
    jobs = []
    for eal in sorted(glob.glob(os.path.join(sys.argv[1], "**", "*.eal"), recursive=True)):
        name = os.path.basename(eal)[:-4].lower()
        if name in maps:
            jobs.append((eal, maps[name]))
        else:
            print("no map for", eal)
    lines = ["# Room reverb for stock maps. Generated by tools/build_reverb.py; read by AudioReverb.cpp."]
    count = right = total = 0
    with multiprocessing.Pool(max(1, (os.cpu_count() or 2) // 2)) as pool:
        for (_, unr), result in zip(jobs, pool.imap(convert, jobs)):
            name = os.path.basename(unr)[:-4]
            if not result:
                print("%-16s skipped: its .eal file is damaged or has another layout" % name)
                continue
            print("%-16s %7d cells, %d of %d actors in the right room" % (name, len(result[0][-1]), result[1], result[2]))
            lines += result[0]; right += result[1]; total += result[2]; count += 1
    open(OUT, "w", newline="\n").write("\n".join(lines) + "\n")
    print("wrote", OUT, os.path.getsize(OUT), "bytes,", count, "maps; %d of %d actors right" % (right, total))


if __name__ == "__main__":
    main()
