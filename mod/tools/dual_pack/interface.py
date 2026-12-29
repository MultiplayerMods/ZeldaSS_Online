"""Prepare paired TPL images and alternate dialogue rows for the native loader."""

import itertools
import struct

from binary import u32
from chinese import ZH_CN
from models import arc, assemble

LAYOUTS = ("DoButton", "FileSelect", "Map2D", "MapField", "MapSky")
BOOKS = ("0-Common", "1-Town", "2-Forest", "3-Mountain", "4-Desert", "5-CenterField")
EN = "US/Object/en_US"
CN = "CN/Object/zh_CN"
MOD_PATHS = [
    ("US/" if name in LAYOUTS[:2] else "") + f"Layout/{name}.arc" for name in LAYOUTS
] + [f"{EN}/{book}.arc" for book in BOOKS]
STOCK_PATHS = [f"Layout/{name}.arc" for name in LAYOUTS] + [
    f"{lang}/{book}.arc" for lang in (EN, CN) for book in BOOKS
]


def texture_pair(stock, alternate):
    # Two ordinary TPL descriptors. The stock image stays at index zero.
    out = bytearray(128)
    struct.pack_into(">7I4s", out, 0, 0x20AF30, 2, 12, 32, 0, 68, 0, b"DLT1")
    formats = []
    for tpl, header in ((stock, 32), (alternate, 68)):
        if struct.unpack_from(">3I", tpl) != (0x20AF30, 1, 12) or u32(tpl, 16):
            raise ValueError("Expected a single direct-color TPL")
        start = u32(tpl, 12)
        height, width, fmt, pixels = struct.unpack_from(">HHII", tpl, start)
        if (
            fmt not in (5, 6)
            or width > 256
            or height > 256
            or not width
            or not height
            or width % 4
            or height % 4
            or pixels < start + 36
            or len(tpl) - pixels != width * height * (2 if fmt == 5 else 4)
        ):
            raise ValueError("Unsupported icon dimensions or format")
        formats.append(fmt)
        out[header : header + 36] = tpl[start : start + 36]
        struct.pack_into(">I", out, header + 8, len(out))
        out.extend(tpl[pixels:])
    if formats[0] != formats[1]:
        raise ValueError("Icon formats differ")
    return bytes(out)


def messages(data):
    if data[:10] != b"MsgStdBn\xfe\xff" or u32(data, 18) != len(data):
        raise ValueError("Expected an unmodified big-endian MSBT")
    start = 32
    while data[start : start + 4] != b"TXT2":
        start = (start + 31 + u32(data, start + 4)) & ~15
    size = u32(data, start + 4)
    raw = data[start + 16 : start + 16 + size]
    count = u32(raw, 0)
    if count > 65535 or len(raw) != size or (start + 31 + size) & ~15 != len(data):
        raise ValueError("Expected TXT2 to be the final MSBT section")
    offsets = [u32(raw, 4 + i * 4) for i in range(count)] + [size]
    if offsets[0] != 4 + 4 * count or any(
        a >= b or a % 2 for a, b in itertools.pairwise(offsets)
    ):
        raise ValueError("Invalid MSBT string offsets")
    return start, [raw[a:b] for a, b in itertools.pairwise(offsets)]


def chinese_rows(name, rows):
    result = rows.copy()
    group = name.split("/")[-1].removesuffix(".msbt")
    for original, replacement, groups in ZH_CN:
        for index in groups.get(group, ()):
            text = result[index].decode("utf-16-be", "surrogatepass")
            if original not in text:
                raise ValueError(f"Unexpected Chinese text in {name}, row {index}")
            result[index] = text.replace(original, replacement).encode(
                "utf-16-be", "surrogatepass"
            )
    return result


def dialogue_pair(stock, alternate=None, *, chinese=None):
    start, rows = messages(stock)
    if chinese:
        other = chinese_rows(chinese, rows)
    else:
        pos, other = messages(alternate)
        if (
            pos != start
            or len(rows) != len(other)
            or stock[:18] != alternate[:18]
            or stock[22:start] != alternate[22:start]
        ):
            raise ValueError("Message labels or attributes differ")
    changes = [i for i in range(len(rows)) if rows[i] != other[i]]
    if not changes:
        return stock
    # The game's MSBT reader normalizes control codes in place. Let it process
    # each extra string exactly once, then switch offsets on the original IDs.
    all_rows = rows + [other[i] for i in changes]
    txt = bytearray(4 + 4 * len(all_rows))
    struct.pack_into(">I", txt, 0, len(all_rows))
    offsets = []
    for i, row in enumerate(all_rows):
        offsets.append(len(txt))
        struct.pack_into(">I", txt, 4 + 4 * i, len(txt))
        txt.extend(row)
    links = bytearray()
    for j, i in enumerate(changes):
        links.extend(struct.pack(">III", i, offsets[i], offsets[len(rows) + j]))
    out = bytearray(stock[:start])
    for tag, payload in ((b"TXT2", txt), (b"LNK2", links)):
        out.extend(struct.pack(">4sI8x", tag, len(payload)))
        out.extend(payload)
        out.extend(b"\xab" * (-len(out) % 16))
    struct.pack_into(">H", out, 14, struct.unpack_from(">H", stock, 14)[0] + 1)
    struct.pack_into(">I", out, 18, len(out))
    return bytes(out)


def build(romfs, model, target):
    for path in STOCK_PATHS:
        source = romfs / path
        if not source.is_file():
            raise ValueError(f"Missing interface input: {source}")
        files = arc(source.read_bytes())
        is_layout = path.startswith("Layout/")
        zh = path.startswith(CN + "/")
        if not zh:
            mod_path = "US/" + path if source.stem in LAYOUTS[:2] else path
            custom = arc((model / mod_path).read_bytes())
            if files.keys() != custom.keys():
                raise ValueError(f"Mismatched archive entries in {path}")
        changed = 0
        for name, original in files.items():
            if zh:
                if not name.endswith(".msbt"):
                    continue
                result = dialogue_pair(original, chinese=name)
            elif original == custom[name]:
                continue
            elif is_layout and name.endswith(".tpl"):
                result = texture_pair(original, custom[name])
            elif not is_layout and name.endswith(".msbt"):
                result = dialogue_pair(original, custom[name])
            else:
                raise ValueError(f"Unexpected replacement in {path}: {name}")
            if result != original:
                files[name] = result
                changed += 1
        if not changed or (
            is_layout and changed != (1 if source.stem in LAYOUTS[:2] else 2)
        ):
            raise ValueError(f"Unexpected number of changed resources in {path}")
        out = target / path
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(assemble(files))
        print(f"  {path} ({changed} paired resources)", flush=True)
