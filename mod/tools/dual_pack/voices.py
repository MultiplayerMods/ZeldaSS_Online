"""Build the 7,962-entry sound table used by the multiplayer module."""

import collections
import struct

from binary import cstring, u32


class Brsar:
    def __init__(self, stream):
        self.f = stream
        header = stream.read(64)
        if header[:4] != b"RSAR" or not 0 < u32(header, 32) <= 4 << 20:
            raise ValueError("Expected a WZSound BRSAR archive")
        stream.seek(0, 2)
        # Some releases include 160 trailing bytes outside the declared archive.
        if stream.tell() < u32(header, 8):
            raise ValueError("Incomplete WZSound archive")
        stream.seek(0)
        self.d = d = stream.read(u32(header, 32))
        s = u32(d, 16) + 8
        self.info = i = u32(d, 24) + 8
        t = s + u32(d, s)
        if not (u32(d, t) < 65536):
            raise ValueError("Invalid BRSAR symbol table")
        self.names = [cstring(d, s + u32(d, t + 4 + j * 4)) for j in range(u32(d, t))]
        offsets = [i + u32(d, i + 8 * j + 4) for j in range(5)]
        if [u32(d, h) for h in offsets] != [6466, 412, 23, 1998, 704]:
            raise ValueError("Use the original WZSound and the Version2 replacement")
        self.entries = [references(self, h) for h in offsets]


def write_u32(d, p, n):
    struct.pack_into(">I", d, p, n)


def words(*n):
    return struct.pack(">" + str(len(n)) + "I", *n)


def references(ar, pos):
    if not (u32(ar.d, pos) < 65536):
        raise ValueError("Unexpected BRSAR layout in references")
    return [ar.info + u32(ar.d, pos + 8 + j * 8) for j in range(u32(ar.d, pos))]


def read_range(ar, off, n):
    if n > 128 << 20:
        raise ValueError("Invalid BRSAR block size")
    ar.f.seek(off)
    d = ar.f.read(n)
    if len(d) != n:
        raise ValueError("Truncated BRSAR")
    return d


def group(ar, h):
    return references(ar, ar.info + u32(ar.d, h + 36))


FILE_IDS = [x for x in range(239, 252) if x != 246] + [362, 363]
ALTERNATE_IDS = {x: 1998 + i for i, x in enumerate(FILE_IDS)}


def wave_indices(b):
    if b[:4] == b"RBNK":
        found = set()
        if u32(b, 16) != 32:
            raise ValueError("Unexpected BRSAR layout in wave_indices")
        for j in range(u32(b, 40)):
            mode, ptr = struct.unpack_from(">2I", b, 44 + j * 8)
            if mode == 0 and ptr == 0:
                continue
            if not (mode == 0x1010000 and ptr != 0):
                raise ValueError("Unexpected BRSAR layout in wave_indices")
            found.add(u32(b, 40 + ptr))
        if not found:
            raise ValueError("Unexpected BRSAR layout in wave_indices")
        return found
    if not (b[:4] == b"RWSD" and u32(b, 16) == 32):
        raise ValueError("Unexpected BRSAR layout in wave_indices")
    data = 40
    indices = set()
    for x in range(u32(b, data)):
        off = data + u32(b, data + 8 + 8 * x)
        notes = data + u32(b, off + 20)
        for y in range(u32(b, notes)):
            note = data + u32(b, notes + 8 + 8 * y)
            indices.add(u32(b, note))
    return indices


def select_wave(w, indices):
    if w[:4] != b"RWAR":
        raise ValueError("Unexpected BRSAR layout in select_wave")
    p = u32(w, 24)
    out = bytearray(w[: p + 32])
    if not (w[p : p + 4] == b"DATA" and max(indices) < u32(w, 40)):
        raise ValueError("Unexpected BRSAR layout in select_wave")
    # Keep RWSD note indices, avoid multiplying the unrelated sounds shared by other banks.
    ref = {}
    for i in sorted(indices):
        a = 48 + i * 12
        o = p + u32(w, a)
        n = u32(w, a + 4)
        if not (
            w[o : o + 4] == b"RWAV"
            and o + n <= len(w)
            and n == u32(w, o + 8)
            and n % 32 == 0
        ):
            raise ValueError("Unexpected BRSAR layout in select_wave")
        ref[i] = (len(out) - p, n)
        out += w[o : o + n]
    fallback = ref[min(indices)]
    for j in range(u32(w, 40)):
        struct.pack_into(">2I", out, 48 + j * 12, *ref.get(j, fallback))
    write_u32(out, 8, len(out))
    write_u32(out, 28, len(out) - p)
    write_u32(out, p + 4, len(out) - p)
    return out


def build(stock, voice, out):
    with stock.open("rb") as base, voice.open("rb") as female, out.open("xb") as stream:
        merge(base, female, stream)


def merge(base, female, stream):
    stock = Brsar(base)
    alternate = Brsar(female)
    metadata = bytearray(stock.d)
    info = stock.info
    if stock.names != alternate.names:
        raise ValueError("Mismatched sound names")

    def add(buf):
        o = len(metadata)
        metadata.extend(buf)
        return o

    def table(entries):
        return add(
            words(len(entries)) + b"".join(words(0x1000000, h - info) for h in entries)
        )

    # Extend every group containing player voices with just its matching female wave sounds.
    extra = collections.defaultdict(list)
    payload = []  # (source offset, length, appended bytes, metadata field)
    file_start = len(metadata)
    for j, h in enumerate(stock.entries[4]):
        original = group(stock, h)
        new = original[:]
        replacements = group(alternate, alternate.entries[4][j])
        off, length, w, n = struct.unpack_from(">4I", metadata, h + 16)
        if not (off + length == w and off % 32 == 0 and n % 32 == 0):
            raise ValueError("Invalid group offsets")
        if not (
            payload[-1][0] + payload[-1][1] == off
            if payload
            else off == file_start + 32
        ):
            raise ValueError("Noncontiguous group payload")
        descriptors = bytearray()
        samples = bytearray()
        for k, q in enumerate(original):
            file_id, p, sz, _wo, _wl = struct.unpack_from(">5I", metadata, q)
            if file_id not in ALTERNATE_IDS:
                continue
            elem = replacements[k]
            if u32(alternate.d, elem) != file_id:
                raise ValueError("Voice file ID mismatch")
            source_group = alternate.entries[4][j]
            raw = read_range(
                alternate,
                u32(alternate.d, source_group + 16) + u32(alternate.d, elem + 4),
                u32(alternate.d, elem + 8),
            )
            if raw != read_range(stock, off + p, sz):
                raise ValueError("Different sound descriptor")
            fw = read_range(
                alternate,
                u32(alternate.d, source_group + 24) + u32(alternate.d, elem + 12),
                u32(alternate.d, elem + 16),
            )
            waves = select_wave(fw, wave_indices(raw))
            extra[file_id].append((j, len(new), len(waves)))
            new.append(
                add(
                    words(
                        ALTERNATE_IDS[file_id],
                        length + len(descriptors),
                        len(raw),
                        n + len(samples),
                        len(waves),
                        0,
                    )
                )
            )
            descriptors += raw
            samples += waves
        if len(new) > len(original):
            write_u32(metadata, h + 36, table(new) - info)
        payload.extend([(off, length, descriptors, h + 16), (w, n, samples, h + 24)])
    # File and bank indices in the stock tables remain stable.
    file_entries = stock.entries[3].copy()
    for file_id in FILE_IDS:
        if len(file_entries) != ALTERNATE_IDS[file_id]:
            raise ValueError("Invalid voice mapping")
        if not extra[file_id]:
            raise ValueError("Missing voice group")
        refs = [add(words(j, k)) for j, k, n in extra[file_id]]
        t = table(refs)
        file_entries.append(
            add(
                words(
                    u32(metadata, file_entries[file_id]),
                    max(n for j, k, n in extra[file_id]),
                    0xFFFFFFFF,
                    0,
                    0,
                    0x1000000,
                    t - info,
                )
            )
        )
    write_u32(metadata, info + 28, table(file_entries) - info)
    banks = stock.entries[1].copy()
    for bank_id in (6, 7):
        h = banks[bank_id]
        file_id = u32(metadata, h + 4)
        if not (file_id == 356 + bank_id and banks[bank_id + 1] - h == 12):
            raise ValueError("Unexpected sequence bank")
        q = add(metadata[h : h + 12])
        write_u32(metadata, q + 4, ALTERNATE_IDS[file_id])
        banks.append(q)
    write_u32(metadata, info + 12, table(banks) - info)
    sound_entries = stock.entries[0].copy()
    # Append local alternate voices, then both remote ranges in protocol order.
    for female_channel, remote in [(True, False), (False, True), (True, True)]:
        # The last two scripted scene sounds (player 20) are local only.
        for idx in range(532, 1030 if remote else 1032):
            old = sound_entries[idx]
            file_id = u32(metadata, old + 4)
            n = stock.entries[0][idx + 1] - old
            if idx < 1028:
                if not (
                    file_id in ALTERNATE_IDS and metadata[old + 22] == 3 and n == 72
                ):
                    raise ValueError("Unexpected wave sound")
            else:
                if not (
                    file_id == 772
                    and metadata[old + 22] == 1
                    and n == 76
                    and u32(metadata, old + 48) in (6, 7)
                ):
                    raise ValueError("Unexpected sequence sound")
            if u32(metadata, old + 8) != (6 if idx < 1030 else 20):
                raise ValueError("Unexpected sound player")
            h = add(metadata[old : old + n])
            sound_entries.append(h)
            for shift in [16, 28]:
                if not (old < info + u32(metadata, old + shift) < old + n):
                    raise ValueError("Invalid reference within sound entry")
                write_u32(metadata, h + shift, u32(metadata, old + shift) + h - old)
            if female_channel:
                if idx < 1028:
                    write_u32(metadata, h + 4, ALTERNATE_IDS[file_id])
                else:
                    write_u32(metadata, h + 48, 412 + u32(metadata, h + 48) - 6)
            if remote:
                write_u32(metadata, h + 8, 5)
                metadata[h + 20] = max(1, int(metadata[h + 20] * 0.82))
    if not (len(sound_entries) == 7962 and len(banks) == 414):
        raise ValueError("Incorrect output sound or bank count")
    write_u32(metadata, info + 4, table(sound_entries) - info)
    metadata.extend(bytes(-len(metadata) % 32))
    size = len(metadata) - info + 8
    write_u32(metadata, 28, size)
    write_u32(metadata, info - 4, size)
    write_u32(metadata, 32, len(metadata))
    pos = len(metadata) + 32
    for off, length, extension, h in payload:
        if len(extension) % 32 != 0:
            raise ValueError("Unaligned voice data")
        write_u32(metadata, h, pos)
        write_u32(metadata, h + 4, length + len(extension))
        pos += length + len(extension)
    if pos >= 0x80000000:
        raise ValueError("Sound archive exceeds 2 GiB")
    write_u32(metadata, 8, pos)
    write_u32(metadata, 36, pos - len(metadata))
    stream.write(metadata)
    stream.write(b"FILE" + words(pos - len(metadata)) + bytes(24))
    for off, length, extension, h in payload:
        if stream.tell() != u32(metadata, h):
            raise ValueError("Incorrect output group position")
        for start in range(0, length, 4 << 20):
            stream.write(read_range(stock, off + start, min(4 << 20, length - start)))
        stream.write(extension)
    if stream.tell() != pos:
        raise ValueError("Incorrect output archive length")
