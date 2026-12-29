import struct


def u32(d, o):
    return struct.unpack_from(">I", d, o)[0]


def cstring(d, o):
    return bytes(d[o : d.index(0, o)]).decode("ascii")
