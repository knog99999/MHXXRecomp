"""Build an optional MHXX equipment-name mod from two local Korean patch directories."""

import argparse
from pathlib import Path
import re
import struct
import tempfile


# Each weapon entry has a name and a description. Armor groups the five names
# together, followed by the five descriptions. There is no weapon table 05.
TABLES = {f'weapon{i:02d}MsgData': 1 for i in range(15) if i != 5}
TABLES['armorSeriesData'] = 5
HEADER = struct.Struct('<4s9I')


def read_table(path, stem):
    """Read only the unlabelled UTF-8 GMD layout used by these equipment tables."""
    data = path.read_bytes()
    if len(data) < HEADER.size:
        raise ValueError(f'{path}: truncated GMD')
    magic, version, _, _, _, labels, count, label_bytes, size, length = HEADER.unpack_from(data)
    start = HEADER.size + length + 1
    if (magic != b'GMD\0' or version != 0x10302 or labels or label_bytes
            or data[HEADER.size:start] != stem.encode('ascii') + b'\0'
            or not count or start + size != len(data) or not data.endswith(b'\0')):
        raise ValueError(f'{path}: unsupported GMD header or size')
    strings = data[start:-1].decode('utf-8').split('\0')
    if len(strings) != count:
        raise ValueError(f'{path}: incorrect string count')
    return data[:start], strings


def convert(base, translation, stem, width):
    header, original = read_table(base, stem)
    _, translated = read_table(translation, stem)
    if len(original) != len(translated) or len(original) % (2 * width):
        raise ValueError(f'{stem}: incompatible record counts')

    changed = 0
    has_korean = False
    for i, name in enumerate(translated):
        if i % (2 * width) >= width:
            continue
        if any(c in name or c in original[i] for c in '\r\n<>'):
            raise ValueError(f'{stem}: unexpected formatting in name slot {i}')
        # Keep the original if the translation lacks a Korean name.
        if re.search('[가-힣]', name):
            has_korean = True
            if name != original[i]:
                original[i] = name
                changed += 1
    if not has_korean:
        raise ValueError(f'{translation}: no Korean translation')
    payload = ('\0'.join(original) + '\0').encode('utf-8')
    # Preserve the MHXX header, including its language and table identifier.
    return header[:32] + struct.pack('<I', len(payload)) + header[36:] + payload, changed


def build(base, translation, output):
    if output.exists() or output.is_symlink():
        raise FileExistsError(f'{output} already exists. Choose a new mod directory.')
    total = 0
    # The mod loader ignores dot directories. Publish only after all tables pass.
    with tempfile.TemporaryDirectory(dir=output.parent, prefix='.names-') as tmp:
        mod = Path(tmp) / 'mod'
        tables = mod / 'romfs/nativeNX/table'
        tables.mkdir(parents=True)
        for stem, width in TABLES.items():
            filename = f'{stem}_jpn.gmd'
            data, changed = convert(base / filename, translation / f'{stem}_eng.gmd', stem, width)
            (tables / filename).write_bytes(data)
            total += changed
        mod.rename(output)
    return total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path, help='MHXX table directory (*_jpn.gmd)')
    parser.add_argument('translation', type=Path, help='Korean MHGU table directory (*_eng.gmd)')
    parser.add_argument('output', type=Path, help='new mod directory under mods/')
    args = parser.parse_args()
    try:
        changed = build(args.base, args.translation, args.output)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(f'{args.output}: updated {changed} name slots in {len(TABLES)} tables')


if __name__ == '__main__':
    main()
