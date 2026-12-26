"""Strict ESP-IDF NVS reader and small unencrypted V2 writer for the WROVER lab."""
from binascii import crc32
from struct import pack, unpack_from


class Invalid(ValueError):
    """Validation failure with no secret values in the error message."""


def require(condition, reason):
    if not condition:
        raise Invalid(reason)


def crc(data):
    return crc32(data, 0xFFFFFFFF)


def u32(data, offset):
    return unpack_from("<I", data, offset)[0]


def cstring(data):
    require(b"\0" in data, "unterminated string")
    return data.split(b"\0", 1)[0].decode("utf-8")


def read(data):
    """Read live items only. Reject interrupted writes instead of guessing a winner."""
    require(len(data) >= 12288 and len(data) % 4096 == 0, "invalid NVS size")
    pages, names, items, chunks, indexes = set(), {}, {}, {}, {}
    for start in range(0, len(data), 4096):
        page = data[start:start+4096]
        if page == b"\xff" * 4096:
            continue
        state, seq, version = unpack_from("<IIB", page)
        require(state in (0xFFFFFFFE, 0xFFFFFFFC) and version in (254, 255)
                and u32(page, 28) == crc(page[4:28]) and seq not in pages,
                "invalid, encrypted or unfinished NVS page")
        pages.add(seq)
        bits = int.from_bytes(page[32:64], "little")
        i = 0
        while i < 126:
            status = (bits >> (2*i)) & 3
            pos = 64 + i*32
            entry = page[pos:pos+32]
            if status != 2:
                require(status == 0 or (status == 3 and entry == b"\xff"*32),
                        "incomplete NVS item")
                i += 1
                continue
            ns, kind, span, chunk = entry[:4]
            require(crc(entry[:4]+entry[8:]) == u32(entry, 4)
                    and 1 <= span <= 126-i and ns < 255, "bad NVS item CRC or span")
            name = cstring(entry[8:24])
            require(name != "", "empty NVS key")
            key = (ns, name)
            if kind in (0x21, 0x41, 0x42):
                length = unpack_from("<H", entry, 24)[0]
                require(span == 1 + (length+31)//32
                        and all(((bits >> (2*j)) & 3) == 2 for j in range(i+1, i+span)),
                        "invalid NVS payload span")
                val = page[pos+32:pos+32+length]
                require(crc(val) == u32(entry, 28), "bad NVS data CRC")
                if kind == 0x21:
                    require(val.endswith(b"\0") and not b"\0" in val[:-1], "invalid NVS string")
                    val = cstring(val)
            else:
                require(span == 1 and kind in (1, 2, 4, 8, 17, 18, 20, 24, 0x48),
                        "unknown NVS type")
                val = int.from_bytes(entry[24:24+(kind & 15)], "little", signed=kind < 32 and bool(kind & 16))
            if ns == 0:
                require(kind == 1 and 0 < val < 255 and val not in names and name not in names.values(),
                        "invalid NVS namespace")
                names[val] = name
            elif kind == 0x42:
                require(version == 254 and (key, chunk) not in chunks, "duplicate NVS blob chunk")
                chunks[key, chunk] = val
            elif kind == 0x48:
                require(version == 254 and key not in indexes, "duplicate NVS blob index")
                indexes[key] = unpack_from("<IBB", entry, 24)
            else:
                require(key not in items, "duplicate NVS key")
                items[key] = val
            i += span

    for key, (size, count, first) in indexes.items():
        require(key not in items and first in (0, 128) and 1 <= count <= 127,
                "invalid NVS blob index")
        parts = [chunks.pop((key, j), None) for j in range(first, first+count)]
        require(None not in parts, "incomplete NVS blob")
        items[key] = b"".join(parts)
        require(len(items[key]) == size, "bad NVS blob length")
    require(not chunks and all(ns in names for ns, _ in items), "orphan NVS entries")
    return {(names[i], key): val for (i, key), val in items.items()}


def build(values, size=0x4000):
    """Encode u8, string and small blob values. Always reserve a blank GC page."""
    require(size >= 12288 and size % 4096 == 0, "bad NVS size")
    image = bytearray(b"\xff" * size)
    offset = used = 0
    namespaces = {}

    def add(ns, key, kind, value, chunk=255, payload=b""):
        nonlocal offset, used
        name = key.encode()
        span = 1 + (len(payload)+31)//32
        require(0 < len(name) <= 15 and b"\0" not in name and span <= 126,
                "NVS key or value too large")
        if used + span > 126:
            image[offset] = 0xFC
            offset += 4096
            used = 0
        require(offset <= size-8192, "not enough NVS space")
        if not used:
            header = pack("<IB", offset//4096, 254).ljust(24, b"\xff")
            image[offset:offset+32] = pack("<I", 0xFFFFFFFE) + header + pack("<I", crc(header))
        for index in range(used, used+span):
            image[offset+32+index//4] &= ~(1 << (index%4 * 2))
        pos = offset + 64 + used*32
        head = bytes((ns, kind, span, chunk))
        tail = name.ljust(16, b"\0") + value.ljust(8, b"\xff")
        image[pos:pos+32] = head + pack("<I", crc(head+tail)) + tail
        image[pos+32:pos+32+len(payload)] = payload
        used += span

    for (namespace, key), value in values.items():
        if namespace not in namespaces:
            namespaces[namespace] = len(namespaces)+1
            add(0, namespace, 1, bytes([namespaces[namespace]]))
        ns = namespaces[namespace]
        if isinstance(value, int):
            add(ns, key, 1, bytes([value]))
        else:
            blob = isinstance(value, bytes)
            data = value if blob else value.encode()+b"\0"
            add(ns, key, 0x42 if blob else 0x21, pack("<HHI", len(data), 65535, crc(data)),
                0 if blob else 255, data)
            if blob:
                add(ns, key, 0x48, pack("<IBB", len(data), 1, 0))
    result = bytes(image)
    require(read(result) == values, "NVS round trip verification failed")
    return result
