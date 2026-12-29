"""Merge the alternate resources into stock U8 archives."""

import struct
from hashlib import sha256

from binary import cstring, u32
from lz11 import compress, decompress


def nodes(d):
    if d[:4] != b"U\xaa8-":
        raise ValueError("Unexpected archive layout in nodes")
    root = u32(d, 4)
    num = u32(d, root + 8)
    names = root + 12 * num
    dirs = []
    for j in range(num):
        a, b, c = struct.unpack_from(">III", d, root + 12 * j)
        if j == 0:
            continue
        while dirs and dirs[-1][0] <= j:
            dirs.pop()
        name = cstring(d, names + (a & 0xFFFFFF))
        if a >> 24:
            dirs.append((c, name))
            continue
        yield "/".join([q[1] for q in dirs] + [name]), b, c


def arc(d):
    files = {}
    for n, o, s in nodes(d):
        if n in files or o + s > len(d):
            raise ValueError("Invalid U8 entry: " + n)
        files[n] = d[o : o + s]
    return files


def assemble(files):
    tree = {}
    for path, value in files.items():
        where = tree
        parts = path.split("/")
        if not (all(parts) and ".." not in parts):
            raise ValueError("Unexpected archive layout in assemble")
        for name in parts[:-1]:
            where = where.setdefault(name, {})
        if parts[-1] in where:
            raise ValueError("Unexpected archive layout in assemble")
        where[parts[-1]] = value
    entries = []
    names = bytearray()
    body = []

    def walk(n, parent, name):
        pos = len(entries)
        off = len(names)
        names.extend(name.encode("ascii") + b"\0")
        if isinstance(n, dict):
            entries.append(None)
            for k, v in n.items():
                walk(v, pos, k)
            entries[pos] = (off | 1 << 24, parent, len(entries))
        else:
            entries.append((off, 0, len(n)))
            body.append((pos, n))

    walk(tree, 0, "")
    count = len(entries)
    sz = 12 * count + len(names)
    offset = (32 + sz + 31) & ~31
    buf = bytearray(offset)
    struct.pack_into(">4I", buf, 0, 0x55AA382D, 32, sz, offset)
    buf[32 + count * 12 : 32 + sz] = names
    for i, b in body:
        buf.extend(bytes(-len(buf) % 32))
        a, _, c = entries[i]
        entries[i] = (a, len(buf), c)
        buf.extend(b)
    for i, entry in enumerate(entries):
        struct.pack_into(">III", buf, 32 + i * 12, *entry)
    if arc(buf) != files:
        raise ValueError("U8 reassembly failed verification")
    return bytes(buf)


def texture_blocks(t):
    if t[:4] != b"DFvN":
        raise ValueError("Unexpected archive layout in texture_blocks")
    off = 16
    info = []
    while off < len(t):
        magic, sz, n, delta, k, i, j = struct.unpack_from("<4sIQQIII", t, off)
        if not (
            magic == b"HBvN" and sz == 36 and delta >= 36 and off + delta + n <= len(t)
        ):
            raise ValueError("Unexpected archive layout in texture_blocks")
        info.append((off, k, i, j, delta, n))
        off += delta + n
    if off != len(t):
        raise ValueError("Unexpected archive layout in texture_blocks")
    return info


def bundles(d):
    b = texture_blocks(d)
    if not (len(b) % 2 == 1 and b[-1][1] == 5):
        raise ValueError("Unexpected archive layout in bundles")
    for j in range(0, len(b) - 1, 2):
        o, k, _i, _q, x, n = b[j]
        p, data_kind, _i2, _q2, y, m = b[j + 1]
        if not (k == 2 and data_kind == 3):
            raise ValueError("Unexpected archive layout in bundles")
        yield (
            j // 2,
            struct.unpack_from("<QIIIIIIII", d, o + x),
            sha256(d[p + y : p + y + m]).digest(),
            (o, x, n, p, y, m),
        )


def split_textures(xt, subset):
    table = list(bundles(xt))
    out = bytearray(xt[:16])

    def block(kind, index, tag, data):
        pad = 36 + ((-(len(out) + 36)) % 512 if kind == 3 else 0)
        out.extend(
            struct.pack("<4sIQQIII", b"HBvN", 36, len(data), pad, kind, index, tag)
        )
        out.extend(bytes(pad - 36))
        out.extend(data)

    for j, i in enumerate(subset):
        o, x, n, p, y, m = table[i][3]
        header = bytearray(xt[o + x : o + x + n])
        raw = xt[p + y : p + y + m]
        # Three replaced images are single-level, but still carry stock allocation and offset words.
        # No change to the encoded image data. The standalone texture stream uses relative mip offsets.
        if not (len(header) == 120 and struct.unpack_from("<I", header, 32) == (1,)):
            raise ValueError("Incompatible clawshot textures")
        struct.pack_into("<Q", header, 0, m)
        struct.pack_into("<I", header, 36, m)
        struct.pack_into("<I", header, 40, 0)
        block(2, 2 * j, j, header)
        block(3, 2 * j + 1, j, raw)
    j = len(subset)
    block(5, 2 * j, 0, struct.pack("<6I", 0, 0, j, j, 0, 0))
    if [s[2] for s in bundles(out)] != [table[i][2] for i in subset]:
        raise ValueError("Incompatible clawshot textures")
    return bytes(out)


def model_archive(template, model, images):
    layout = {n: (off, data_kind) for n, off, data_kind in nodes(template)}
    a, b = layout["g3d/model.brres"]
    c, _e = layout["g3d/model.xtx"]
    if not ((a, c, len(model) % 32) == (128, 128 + b, 0)):
        raise ValueError("Unexpected archive layout in model_archive")
    d = bytearray(template[:a])
    struct.pack_into(">I", d, 64, len(model))
    struct.pack_into(">II", d, 72, a + len(model), len(images))
    out = bytes(d) + model + images
    if arc(out) != {"g3d/model.brres": model, "g3d/model.xtx": images}:
        raise ValueError("Unexpected archive layout in model_archive")
    return out


def merge_objects(original, new):
    if not (len(original) == len(new) == 98 and original.keys() == new.keys()):
        raise ValueError("Incompatible ObjectPack (expected stock and Linkle HW)")
    if not (
        sorted(k for k in original if original[k] != new[k])
        == ["oarc/Alink.arc", "oarc/PLCompItem.arc"]
    ):
        raise ValueError("Incompatible ObjectPack (expected stock and Linkle HW)")
    original["oarc/Flink.arc"] = new["oarc/Alink.arc"]
    # Isolate the three clawshot textures so Link still uses the stock equipment bank.
    female = arc(new["oarc/PLCompItem.arc"])
    male = arc(original["oarc/PLCompItem.arc"])
    if not (
        len(female) == len(male) == 31
        and sorted(k for k, v in male.items() if female[k] != v)
        == ["dat/EquipHookShot.brresC", "dat/PLCompItem.xtx"]
    ):
        raise ValueError("Incompatible ObjectPack (expected stock and Linkle HW)")
    key = "dat/PLCompItem.xtx"
    variants = list(bundles(female[key]))
    vanilla = list(bundles(male[key]))
    changed = [a[0] for a, b in zip(variants, vanilla) if a[:3] != b[:3]]
    if not (len(variants) == len(vanilla) == 67 and changed == [22, 23, 24]):
        raise ValueError("Incompatible ObjectPack (expected stock and Linkle HW)")
    hook = decompress(female["dat/EquipHookShot.brresC"])
    xt = split_textures(female[key], changed)
    original["oarc/FHook.arc"] = model_archive(original["oarc/Bird_Link.arc"], hook, xt)


def merge(stock, custom, objects, progress=None):
    original = arc(decompress(stock))
    new = {k.removeprefix("./"): v for k, v in arc(decompress(custom)).items()}
    if objects:
        merge_objects(original, new)
    else:
        trial = "oarc/PLSiren.arc"
        if original.keys() != new.keys() or [
            k for k in original if original[k] != new[k]
        ] != [trial]:
            raise ValueError("Expected only the Silent Realm outfit to differ")
        original["oarc/FLSiren.arc"] = new[trial]
    data = assemble(dict(sorted(original.items(), key=lambda pair: pair[0].lower())))
    packed = compress(data, progress)
    if decompress(packed) != data:
        raise ValueError("Failed LZ11 round trip")
    return packed
