"""Check Android map bounds and sprite culling against the local resource pack."""
import csv
import lzma
import struct
from pathlib import Path

root = Path("resources/assets/common/game_res")


def uint(data, pos, size=2):
    return int.from_bytes(data[pos:pos + size], 'little')


def decompress(data):
    # Com2uS stores extra metadata in the high half of the LZMA length.
    size = uint(data, 5, 4)
    unpack = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
    raw = unpack.decompress(data[:9] + bytes(4) + data[13:], max_length=size)
    assert len(raw) == size
    return raw


def read(name):
    data = (root / (name + '.dat.jpg')).read_bytes()
    if name == 'map':
        data = data[8:]
    return decompress(data[2:]) if data.startswith(b'\x01\x00\x5d') else data[1:] if data[0] == 0 else data


def sprites(name):
    raw = read(name)
    offsets = [uint(raw, 16 + 3 * i, 3) for i in range(uint(raw, 4) + 1)]
    result = []
    for a, b in zip(offsets, offsets[1:]):
        block = raw[a & 0x7fffff:b & 0x7fffff]
        if a & 0x800000:
            block = decompress(block[1:])
        result.append(struct.unpack_from('<BBhh', block, 1) if len(block) >= 8 else None)
    return result


def maps():
    pack = read('map')
    count = uint(pack, 0, 4)
    base = 5 + count * 3
    start = base
    for i in range(count):
        end = base + uint(pack, 5 + 3 * i, 3)
        name = 'm' + str(i)
        if (root / (name + '.dat.jpg')).is_file():
            yield i, read(name)
        elif end > start:
            yield i, pack[start + int(pack[start] == 0):end]
        start = end


def audit(idx, raw, tiles, features):
    w, h = raw[2:4]
    p = 4 + 2 * w * h
    base = [value & 4095 for value, in struct.iter_unpack('>H', raw[4:p])]
    fallback = sum(tile >= len(tiles) for tile in base)
    bad = 0
    partial = sum(tile < len(tiles) and tiles[tile] != (16, 16, 0, 0) for tile in base)
    p += 10
    layers = raw[p]
    p += 1
    overhang = cull = placements = rim = 0
    for _ in range(layers):
        mode, count = raw[p] >> 4 & 3, uint(raw, p + 1)
        p += 3
        for _ in range(count):
            x, y, value = struct.unpack_from('>BBH', raw, p)
            p += 4
            kind = value >> 12
            if kind not in (0, 4):
                continue
            placements += 1
            obj = value & (2047 if kind == 4 else 4095)
            atlas = features if kind == 4 else tiles
            if obj >= len(atlas) or not atlas[obj]:
                bad += 1
                continue
            width, height, ax, ay = atlas[obj]
            if kind == 4 and value & 2048:
                ax = width - 1 - ax
            offset = 8 if kind == 4 else 0
            left, top = x * 16 + offset - ax, y * 16 + offset - ay
            if min(left, top) < 0 or left + width > w * 16 or top + height > h * 16:
                overhang += 1
            if kind == 0 and x in (0, w - 1) and mode == 0:
                rim += 1
            if mode == 3 or (kind == 4 and mode == 0):
                cull += max(ax, ay, width - ax, height - ay) > (128 if kind == 4 else 24)
    return [idx, w, h, layers, placements, fallback, bad, partial, overhang, rim, cull]


if __name__ == '__main__':
    tiles, features = sprites('i_tile'), sprites('i_mapfeature')
    rows = [audit(i, data, tiles, features) for i, data in maps()]
    with open('docs/android-map-scan.csv', 'w', newline='', encoding='utf8') as report:
        writer = csv.writer(report, lineterminator='\n')
        writer.writerow(['map_id','width','height','layers','placements','base_fallbacks','bad_refs',
                         'partial_base_tiles','overhangs','side_decorations','cull_risks'])
        writer.writerows(rows)
    print('Maps', len(rows), 'totals', [sum(column) for column in list(zip(*rows))[3:]])
    print('Flagged', [row for row in rows if any(row[5:8]) or row[10]][:10])
