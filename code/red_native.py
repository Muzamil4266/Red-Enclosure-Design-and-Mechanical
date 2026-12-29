"""Required Red Enclosure native engine. Tk stays on its owning thread."""
import ctypes as C
import math
import os
import sys
from functools import lru_cache
from itertools import accumulate
from pathlib import Path
from collections import defaultdict

D, I, B, H = C.c_double, C.c_int, C.c_ubyte, C.c_uint64
P = C.POINTER
try:
    root = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent))
    binary = root / "native_bins" / ("red_core.dll" if os.name == "nt" else "red_core.so")
    dll = C.CDLL(str(binary))
    dll.red_version.argtypes = []
    dll.red_version.restype = I
    if dll.red_version() != 1:
        raise ValueError("Incompatible red_core ABI")
    for fun, result, arguments in (
        (dll.red_path, I, [P(D), I, I, P(D), I, P(D)]),
        (dll.red_shape, None, [P(D), I, P(D), P(D)]),
        (dll.red_inside, I, [P(D), I, P(D)]),
        (dll.red_cables, None, [P(D), I, P(D), P(B)]),
        (dll.red_pairs, None, [P(H), P(I), P(I), I, I, I, I]),
    ):
        fun.argtypes, fun.restype = arguments, result
    STATUS = str(binary)
    LIB = dll
except (AttributeError, OSError, ValueError) as error:
    message = f"Red Enclosure requires a compatible native engine at {binary}.\n{error}"
    if os.name == "nt" and sys.stderr is None:
        C.windll.user32.MessageBoxW(None, message, "Red Enclosure", 16)
    raise ImportError(message) from error


def _array(values):
    return (D * len(values))(*values)


@lru_cache(maxsize=24)
def _basis(kind, count, turns):
    values = []
    for i in range(count):
        if kind == "spring":
            angle = turns * math.pi * i / (count - 1)
        elif kind == "star":
            angle = i * math.pi / (count // 2) - math.pi / 2
        else:
            angle = i * 2 * math.pi / count
        scale = 0.4 if kind == "star" and i % 2 else 1.0
        values.extend((scale * math.cos(angle), scale * math.sin(angle)))
    return _array(values)


def shape(app, kind, x, y, xx, yy, size):
    dx, dy = xx - x, yy - y
    turns = 0
    if kind == "spring":
        turns = app.SPRING_HALF_TURNS
        count = turns * app.SPRING_STEPS + 1
        length = math.hypot(dx, dy)
        if length < 1:
            dx, dy, length = 0., 1., 1.
        r = (size if size is not None else max(12., length * .35)) / 2
        params = [x, y, dx / length, dy / length, r, r * app.SPRING_TILT, length]
    else:
        count = size
        rx, ry = abs(dx) / 2, abs(dy) / 2
        if kind == "star":
            count *= 2
            rx = ry = min(rx, ry)
        params = [(x + xx) / 2, (y + yy) / 2, rx, ry, 0, 0, 0]
    if count <= 0:
        return []
    result = (D * (2 * count))()
    LIB.red_shape(_basis(kind, count, turns), count, _array(params), result)
    return result[:]


def path(app, item, query=None):
    coords = app.canvas.coords(item)
    n = len(coords) // 2
    if not n:
        return [] if query is None else False
    tags = app.canvas.gettags(item)
    mode = 2 if "spring_shape" in tags else int(any(
        tag in tags for tag in ("circle_shape", "box_shape", "star_shape")))
    if query is not None:
        hit = LIB.red_path(_array(coords), n, mode, None, 0, _array(query))
        if hit < 0:
            raise ValueError("Native hit test rejected stroke size")
        return bool(hit)
    cap = 3 + (n-2)*(8 if n < 300 else 3) if mode == 0 and n >= 3 else n + 1
    out = (D * (2 * cap))()
    used = LIB.red_path(_array(coords), n, mode, out, cap, None)
    if used < 0:
        raise ValueError("Unsupported stroke size")
    return list(zip(out[:2*used:2], out[1:2*used:2]))


def inside(app, item, x, y):
    c = app.canvas.coords(item)
    return len(c) >= 6 and bool(LIB.red_inside(_array(c), len(c)//2, _array([x,y])))


def cable_batch(app):
    records, result = [], {}
    for item in app.canvas.find_withtag("cable_shape"):
        c = app.canvas.coords(item)
        result[item] = (True, True)
        if len(c) >= 4:
            records.append((min(c[0],c[-2]), max(c[0],c[-2]), item,
                            (c[0],c[1],c[-2],c[-1],app.stroke_w.get(item,8.),item in app.stroke_w)))
    n = len(records)
    if n:
        records.sort(key=lambda row: row[0])
        margin = max(row[3][4] for row in records) + 1
        bounds = list(accumulate((row[1]+margin for row in records), max))
        bounds.extend(row[0]-margin for row in records)
        flags = (B * (2*n))()
        LIB.red_cables(_array([v for row in records for v in row[3]]), n, _array(bounds), flags)
        for i, row in enumerate(records):
            result[row[2]] = bool(flags[2*i]), bool(flags[2*i+1])
    return result


def clusters(hashes, cancel, limit):
    if not 0 <= limit <= 7:
        raise ValueError("Native duplicate detection requires a distance of 0 to 7")
    n = len(hashes)
    values = (H*n)(*hashes.values())
    parents = (I*n)(*range(n))
    groups = defaultdict(list)
    for i, h in enumerate(values):
        if i % 1024 == 0 and cancel.is_set():
            return []
        for shift in range(0,64,8):
            groups[shift, (h >> shift) & 255].append(i)
    for group in groups.values():
        if cancel.is_set():
            return []
        m = len(group)
        if m < 2:
            continue
        ids = (I*m)(*group)
        block = max(1, 250000 // m)
        for start in range(0,m-1,block):
            if cancel.is_set():
                return []
            LIB.red_pairs(values,parents,ids,m,start,min(m-1,start+block),limit)
    out = defaultdict(list)
    for i, name in enumerate(hashes):
        while parents[i] != i:
            parents[i] = parents[parents[i]]
            i = parents[i]
        out[i].append(name)
    return [group for group in out.values() if len(group)>1]
