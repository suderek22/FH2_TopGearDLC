"""FH2 bundle and material encoding shared with the Eboladrome prop experiment."""
import struct
import zlib

ENTRY = struct.Struct("<4sBBHIIII")


def blobs(data):
    for i in range(struct.unpack_from("<H", data, 6)[0]):
        tag, major, minor, count, meta, start, size, unpacked = ENTRY.unpack_from(data, 16 + i * ENTRY.size)
        if size != unpacked:
            raise ValueError("Unexpected compressed burG blob")
        records = []
        for index in range(count):
            entry = meta + 8 * index
            name, flags, relative = struct.unpack_from("<4sHH", data, entry)
            start_at = entry + relative
            records.append((name, flags, data[start_at:start_at + (flags >> 4)]))
        yield tag, major, minor, records, data[start:start + size]


def bundle(parts):
    result = bytearray(16 + ENTRY.size * len(parts))
    entries = []
    for tag, major, minor, records, payload in parts:
        meta = len(result)
        relative = 8 * len(records)
        for index, (name, flags, value) in enumerate(records):
            if flags >> 4 != len(value):
                raise ValueError("Metadata record size does not match its tag")
            result.extend(struct.pack("<4sHH", name, flags, relative - 8 * index))
            relative += len(value)
        for _, _, value in records:
            result.extend(value)
        entries.append((tag, major, minor, len(records), meta, payload))
    result.extend(bytes(-len(result) % 4))
    start = len(result)
    for i, (tag, major, minor, count, meta, payload) in enumerate(entries):
        result.extend(bytes(-len(result) % 4))
        ENTRY.pack_into(result, 16 + i * ENTRY.size, tag, major, minor, count, meta,
                        len(result), len(payload), len(payload))
        result.extend(payload)
    result.extend(bytes(-len(result) % 4))
    struct.pack_into("<4sHHII", result, 0, b"burG", 1, len(parts), start, len(result))
    return bytes(result)


def material_reference(material_path, diffuse=None, definition=False, color=None, alpha=False):
    name = material_path.rsplit("\\", 1)[-1].rsplit(".", 1)[0].encode("ascii")
    path = material_path.encode("ascii")
    binding = bytes([len(path)]) + path
    properties = bytes(13)
    if diffuse:
        texture = diffuse.encode("ascii")
        properties = (b"\x01\x02\x00" + struct.pack("<IBB", 0x6DD98CD9, 6, len(texture))
                      + texture + struct.pack("<I", zlib.crc32(texture.lower())) + bytes(12))
    elif color is not None:
        properties = (b"\x01\x02\x00" + struct.pack("<IB4f", 0x57C321A6, 1, *color, 1.0)
                      + struct.pack("<I", 0x9038C3BD) + bytes(8))
    return bundle([
        (b"LTAM" if definition else b"ITAM", 1, 0, [(b"emaN", len(name) << 4, name),
                          (b"TSTA", 0x11, bytes([int(alpha)]))], binding),
        (b"RPTM", 2, 0, [], properties),
    ])


_VERTEX_ELEMENT = struct.Struct("<6H2I")


def read_layout(data):
    (name_count,) = struct.unpack_from("<H", data)
    offset = 2
    names = []
    for _ in range(name_count):
        (size,) = struct.unpack_from("<I", data, offset)
        offset += 4
        names.append(data[offset:offset + size])
        offset += size
    (count,) = struct.unpack_from("<H", data, offset)
    offset += 2
    end = offset + count * _VERTEX_ELEMENT.size
    if end + (count + 1) * 4 != len(data):
        raise ValueError("Unexpected vertex layout length")
    elements = list(_VERTEX_ELEMENT.iter_unpack(data[offset:end]))
    words = struct.unpack_from(f"<{count + 1}I", data, end)
    return names, elements, words


def add_instance_elements(vertex_layout, native_instance_layout):
    names, elements, words = read_layout(vertex_layout)
    donor_names, donor_elements, donor_words = read_layout(native_instance_layout)
    instance_names = [name for name in donor_names if name.startswith(b"I_")]
    if names != [name for name in donor_names if name not in instance_names] or len(instance_names) != 5:
        raise ValueError("Unsupported vertex semantics for native prop instancing")
    if any(element[-1] for element in elements):
        raise ValueError("Expected per-vertex input elements")
    output_elements = list(elements)
    output_words = list(words[:-1])
    for element, word in zip(donor_elements, donor_words[:-1], strict=True):
        semantic = donor_names[element[0]]
        if semantic in instance_names:
            output_elements.append((len(names) + instance_names.index(semantic), *element[1:]))
            output_words.append(word)
    if len(output_elements) != len(elements) + len(instance_names):
        raise ValueError("Native instance layout must supply five instance inputs")
    all_names = names + instance_names
    return (struct.pack("<H", len(all_names)) +
            b"".join(struct.pack("<I", len(name)) + name for name in all_names) +
            struct.pack("<H", len(output_elements)) +
            b"".join(_VERTEX_ELEMENT.pack(*element) for element in output_elements) +
            struct.pack(f"<{len(output_words) + 1}I", *output_words, words[-1]))
