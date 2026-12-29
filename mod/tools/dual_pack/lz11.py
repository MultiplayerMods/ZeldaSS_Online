"""Nintendo LZ11 with a 4 KiB sliding window. No native dependencies."""


def compress(data, progress=None):
    size = len(data)
    if not size:
        raise ValueError("Cannot encode an empty archive")
    out = bytearray([17])
    out.extend(
        size.to_bytes(3, "little")
        if size < 1 << 24
        else bytes(3) + size.to_bytes(4, "little")
    )

    # Chain positions with identical three-byte prefixes, newest first.
    latest = {}
    previous = [-1] * 4096
    i = 0
    report_at = 1
    while i < size:
        if progress and i >= report_at:
            progress(i * 100 // size)
            report_at = i + size // 10
        flags = len(out)
        out.append(0)
        for bit in range(7, -1, -1):
            if i == size:
                break
            length = 1
            limit = min(65808, size - i)
            candidate = latest.get(data[i : i + 3], -1)
            window_start = max(0, i - 4096)
            matched = b""
            while candidate >= window_start:
                # Only extend a candidate if it already beats the best match.
                # Compare long common prefixes in C via bytes.startswith.
                if data[candidate + length] == data[i + length] and (
                    length <= 3 or data.startswith(matched, candidate + 3)
                ):
                    n = max(3, length + 1)
                    while n < limit and data[candidate + n] == data[i + n]:
                        n += 1
                    length = n
                    distance = i - candidate - 1
                    if n == limit or n >= 2048:
                        break
                    matched = data[i + 3 : i + n]
                candidate = previous[candidate & 4095]

            if length == 1:
                out.append(data[i])
            else:
                out[flags] |= 1 << bit
                if length <= 16:
                    prefix, width = length - 1, 2
                elif length <= 272:
                    prefix, width = length - 17, 3
                else:
                    prefix, width = 65536 + length - 273, 4
                out.extend(((prefix << 12) | distance).to_bytes(width, "big"))

            for j in range(i, min(i + length, size - 2)):
                if j >= 4096:
                    expired = data[j - 4096 : j - 4093]
                    if latest.get(expired) == j - 4096:
                        del latest[expired]
                key = data[j : j + 3]
                previous[j & 4095] = latest.get(key, -1)
                latest[key] = j
            i += length
    out.extend(bytes(-len(out) % 4))
    return bytes(out)


def decompress(d):
    if d[0] != 17:
        raise ValueError("Expected LZ11 input")
    size = int.from_bytes(d[1:4], "little")
    i = 4
    if not size:
        size = int.from_bytes(d[4:8], "little")
        i = 8
    if not 0 < size <= 64 << 20:
        raise ValueError("Invalid LZ11 archive size")
    out = bytearray()
    while len(out) < size:
        f = d[i]
        i += 1
        for j in range(8):
            if f & (128 >> j):
                h = d[i] >> 4
                k = 3 if h == 0 else 4 if h == 1 else 2
                v = int.from_bytes(d[i : i + k], "big")
                i += k
                n = (
                    (v >> 12) + 1
                    if k == 2
                    else (v >> 12) + 17
                    if k == 3
                    else ((v >> 12) & 65535) + 273
                )
                o = (v & 4095) + 1
                if o > len(out):
                    raise ValueError("Unexpected archive layout in decompress")
                if n <= o:
                    out.extend(out[len(out) - o : len(out) - o + n])
                else:
                    out.extend((out[-o:] * (1 + n // o))[:n])
            else:
                out.append(d[i])
                i += 1
            if len(out) >= size:
                break
    if len(out) != size:
        raise ValueError("Unexpected archive layout in decompress")
    return bytes(out)
