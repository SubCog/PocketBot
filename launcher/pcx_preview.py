"""Minimal PCX decoder for Quake II player-select icons (_i.pcx).

Returns PPM bytes suitable for tkinter PhotoImage(data=..., format='PPM'),
or None if the file cannot be decoded.
"""
from __future__ import annotations

from pathlib import Path
import struct
import zipfile


def _decode_pcx(data: bytes) -> bytes | None:
    if len(data) < 128 or data[0] != 0x0A:
        return None
    encoding = data[2]
    bits = data[3]
    xmin, ymin, xmax, ymax = struct.unpack_from('<HHHH', data, 4)
    width = xmax - xmin + 1
    height = ymax - ymin + 1
    if width < 1 or height < 1 or width > 512 or height > 512:
        return None
    nplanes = data[65]
    bytes_per_line = struct.unpack_from('<H', data, 66)[0]
    if encoding != 1 or bits != 8 or nplanes not in (1, 3) or bytes_per_line < width:
        return None

    # Palette: 256-color VGA at end for 1-plane; or 48-byte header palette (unused here).
    palette = None
    if nplanes == 1:
        if len(data) >= 769 and data[-769] == 0x0C:
            palette = data[-768:]
        else:
            return None

    # RLE decode scanlines
    src = memoryview(data)[128:]
    if nplanes == 1 and palette is not None:
        src = memoryview(data)[128:-769]
    pos = 0
    plane_bytes = bytes_per_line * nplanes
    rows: list[bytes] = []

    def read_rle(count_needed: int) -> bytes | None:
        nonlocal pos
        out = bytearray()
        while len(out) < count_needed:
            if pos >= len(src):
                return None
            b = src[pos]
            pos += 1
            if (b & 0xC0) == 0xC0:
                run = b & 0x3F
                if pos >= len(src):
                    return None
                val = src[pos]
                pos += 1
                out.extend([val] * run)
            else:
                out.append(b)
        return bytes(out[:count_needed])

    for _ in range(height):
        raw = read_rle(plane_bytes)
        if raw is None:
            return None
        if nplanes == 1:
            rows.append(raw[:width])
        else:
            # Planar RGB
            r = raw[0:bytes_per_line][:width]
            g = raw[bytes_per_line:2 * bytes_per_line][:width]
            b = raw[2 * bytes_per_line:3 * bytes_per_line][:width]
            rgb = bytearray()
            for i in range(width):
                rgb.extend((r[i], g[i], b[i]))
            rows.append(bytes(rgb))

    # Build PPM
    if nplanes == 1 and palette is not None:
        rgb_rows = []
        for row in rows:
            buf = bytearray()
            for idx in row:
                o = idx * 3
                buf.extend(palette[o:o + 3])
            rgb_rows.append(bytes(buf))
        body = b''.join(rgb_rows)
    else:
        body = b''.join(rows)

    header = f'P6\n{width} {height}\n255\n'.encode('ascii')
    return header + body


def load_pcx_ppm(path: Path) -> bytes | None:
    try:
        return _decode_pcx(path.read_bytes())
    except OSError:
        return None


def find_skin_icon_ppm(root: Path, mod: str, skin: str) -> bytes | None:
    """Locate players/<model>/<skin>_i.pcx in loose files or PK3/PKZ."""
    if '/' not in skin:
        return None
    model, name = skin.split('/', 1)
    rel = f'players/{model}/{name}_i.pcx'.lower()
    for folder in (root / mod, root / 'baseq2'):
        loose = folder / 'players' / model / f'{name}_i.pcx'
        if loose.is_file():
            ppm = load_pcx_ppm(loose)
            if ppm:
                return ppm
        for archive in list(folder.glob('*.pk3')) + list(folder.glob('*.pkz')):
            try:
                with zipfile.ZipFile(archive) as z:
                    for entry in z.namelist():
                        if entry.replace('\\', '/').lower() == rel:
                            ppm = _decode_pcx(z.read(entry))
                            if ppm:
                                return ppm
            except (OSError, zipfile.BadZipFile):
                continue
    return None
